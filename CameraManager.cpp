#include "CameraManager.h"

#include "AddCameraDialog.h"
#include "CameraWidget.h"
#include "ConsoleWidget.h"
#include "Settings.h"

#include <QBoxLayout>
#include <QDialog>
#include <QLayout>
#include <QMessageBox>
#include <QWidget>

#include <algorithm>
#include <exception>
#include <utility>
#include <vector>

CameraManager::CameraManager(std::vector<geometry::CameraCalibration>& calibrations,
	QBoxLayout* camerasLayout, QWidget* dialogParent)
	: m_calibrations(calibrations)
	, m_camerasLayout(camerasLayout)
	, m_dialogParent(dialogParent)
{
}

void CameraManager::loadAndShowCameras()
{
	std::vector<camera_sdk::CameraDescriptor> cameras;
	try
	{
		auto provider = camera_sdk::makeMvsCameraProvider();
		cameras = provider->enumerate();
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(m_dialogParent, QObject::tr("Camera discovery failed"),
			QString::fromUtf8(exception.what()));
	}
	refreshCameraWidgets(cameras);
}

void CameraManager::openAddCameraDialog()
{
	openCameraAssignmentDialog({});
}

void CameraManager::editCameraAssignment(const QString& cameraId)
{
	openCameraAssignmentDialog(cameraId.toStdString());
}

void CameraManager::openCameraAssignmentDialog(std::string selectedCameraId)
{
	const bool editingExistingCamera = !selectedCameraId.empty();
	std::vector<camera_sdk::CameraDescriptor> cameras;
	try
	{
		auto provider = camera_sdk::makeMvsCameraProvider();
		cameras = provider->enumerate();
	}
	catch (const std::exception& exception)
	{
		QMessageBox::critical(m_dialogParent, QObject::tr("Camera discovery failed"),
			QString::fromUtf8(exception.what()));
		return;
	}

	std::vector<camera_sdk::CameraDescriptor> dialogCameras = cameras;
	if (!selectedCameraId.empty() && std::none_of(dialogCameras.begin(), dialogCameras.end(),
		[&selectedCameraId](const camera_sdk::CameraDescriptor& camera)
		{
			return camera.id == selectedCameraId;
		}))
	{
		const auto savedBinding = std::find_if(m_calibrations.begin(), m_calibrations.end(),
			[&selectedCameraId](const geometry::CameraCalibration& calibration)
			{
				return calibration.cameraId() == selectedCameraId;
			});
		if (savedBinding != m_calibrations.end())
		{
			camera_sdk::CameraDescriptor offlineCamera;
			offlineCamera.id = selectedCameraId;
			offlineCamera.userDefinedName = savedBinding->cameraUserDefinedName();
			offlineCamera.ipAddress = savedBinding->cameraIpAddress();
			dialogCameras.push_back(std::move(offlineCamera));
		}
	}

	if (dialogCameras.empty())
	{
		QMessageBox::information(m_dialogParent, QObject::tr("No cameras found"),
			QObject::tr("No supported cameras were found. Check the camera connection and try again."));
		return;
	}

	AddCameraDialog dialog(dialogCameras, m_calibrations, selectedCameraId, m_dialogParent);
	const int dialogResult = dialog.exec();
	if (dialogResult == AddCameraDialog::DeleteRequestedResult)
	{
		const std::string cameraIdToDelete = dialog.selectedCameraId();
		const std::vector<geometry::CameraCalibration> previousCalibrations = m_calibrations;
		for (geometry::CameraCalibration& calibration : m_calibrations)
		{
			if (calibration.cameraId() == cameraIdToDelete)
			{
				calibration.setCameraId({});
				calibration.setCameraUserDefinedName({});
				calibration.setCameraIpAddress({});
			}
		}
		try
		{
			const settings::Settings settings;
			settings.saveCameraCalibrations(m_calibrations);
		}
		catch (const std::exception& exception)
		{
			m_calibrations = previousCalibrations;
			QMessageBox::critical(m_dialogParent, QObject::tr("Settings error"),
				QString::fromUtf8(exception.what()));
			return;
		}
		LOG_MESSAGE(QObject::tr("Removed camera assignment for camera '%1'")
			.arg(QString::fromStdString(cameraIdToDelete)), LOG_STANDARD);
		refreshCameraWidgets(cameras);
		return;
	}
	if (dialogResult != QDialog::Accepted)
	{
		return;
	}

	const std::string cameraId = dialog.selectedCameraId();
	const std::string calibrationId = dialog.selectedCalibrationId();
	const auto selectedCamera = std::find_if(dialogCameras.begin(), dialogCameras.end(),
		[&cameraId](const camera_sdk::CameraDescriptor& camera) { return camera.id == cameraId; });
	const auto selectedCalibration = std::find_if(m_calibrations.begin(), m_calibrations.end(),
		[&calibrationId](const geometry::CameraCalibration& calibration)
		{
			return calibration.id() == calibrationId;
		});
	if (selectedCamera == dialogCameras.end() || selectedCalibration == m_calibrations.end())
	{
		QMessageBox::critical(m_dialogParent, QObject::tr("Camera assignment failed"),
			QObject::tr("The selected camera or calibration is no longer available."));
		return;
	}

	const std::vector<geometry::CameraCalibration> previousCalibrations = m_calibrations;
	for (geometry::CameraCalibration& calibration : m_calibrations)
	{
		if (calibration.cameraId() == cameraId || &calibration == &*selectedCalibration)
		{
			calibration.setCameraId({});
			calibration.setCameraUserDefinedName({});
			calibration.setCameraIpAddress({});
		}
	}
	selectedCalibration->setCameraId(cameraId);
	selectedCalibration->setCameraUserDefinedName(selectedCamera->userDefinedName);
	selectedCalibration->setCameraIpAddress(selectedCamera->ipAddress);

	try
	{
		const settings::Settings settings;
		settings.saveCameraCalibrations(m_calibrations);
	}
	catch (const std::exception& exception)
	{
		m_calibrations = previousCalibrations;
		QMessageBox::critical(m_dialogParent, QObject::tr("Settings error"),
			QString::fromUtf8(exception.what()));
		return;
	}

	const QString cameraName = QString::fromStdString(selectedCamera->userDefinedName.empty()
		? selectedCamera->id : selectedCamera->userDefinedName);
	const QString calibrationName = QString::fromStdString(selectedCalibration->name());
	if (editingExistingCamera)
	{
		LOG_MESSAGE(QObject::tr("Updated assignment: camera '%1' -> calibration '%2'")
			.arg(cameraName, calibrationName), LOG_STANDARD);
	}
	else
	{
		LOG_MESSAGE(QObject::tr("Added camera '%1' to calibration '%2'")
			.arg(cameraName, calibrationName), LOG_STANDARD);
	}
	refreshCameraWidgets(cameras);
}

void CameraManager::refreshCameraWidgets(
	const std::vector<camera_sdk::CameraDescriptor>& cameras)
{
	if (!m_camerasLayout)
	{
		return;
	}

	while (m_camerasLayout->count() > 0)
	{
		QLayoutItem* item = m_camerasLayout->takeAt(0);
		if (QWidget* widget = item->widget())
		{
			delete widget;
		}
		delete item;
	}

	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		if (calibration.cameraId().empty())
		{
			continue;
		}

		const auto camera = std::find_if(cameras.begin(), cameras.end(),
			[&calibration](const camera_sdk::CameraDescriptor& descriptor)
			{
				return descriptor.id == calibration.cameraId();
			});
		const bool available = camera != cameras.end();
		const std::string userDefinedName = available && !camera->userDefinedName.empty()
			? camera->userDefinedName : calibration.cameraUserDefinedName();
		const std::string ipAddress = available && !camera->ipAddress.empty()
			? camera->ipAddress : calibration.cameraIpAddress();

		auto* cameraWidget = new CameraWidget(calibration.cameraId(), userDefinedName, ipAddress,
			calibration.name(), available, m_camerasLayout->parentWidget());
		QObject::connect(cameraWidget, &CameraWidget::editRequested,
			[this](const QString& id) { editCameraAssignment(id); });
		m_camerasLayout->addWidget(cameraWidget);
	}
	m_camerasLayout->addStretch();
}

