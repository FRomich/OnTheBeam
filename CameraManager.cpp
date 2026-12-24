#include "CameraManager.h"

#include "AddCameraDialog.h"
#include "CameraWidget.h"
#include "MessageLog.h"
#include "FrameBuffer.h"
#include "FrameProcessor.h"
#include "Settings.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QDialog>
#include <QGridLayout>
#include <QLayout>
#include <QMessageBox>
#include <QMetaObject>
#include <QWidget>

#include <algorithm>
#include <exception>
#include <utility>

CameraManager::CameraManager(std::vector<geometry::CameraCalibration>& calibrations,
	QGridLayout* camerasLayout, QWidget* dialogParent,
	TensorRTModel& romaModel, const geometry::BoundingCylinder& cylinder,
	const RoMaSettings& romaSettings)
	: QObject(nullptr)
	, m_calibrations(calibrations)
	, m_camerasLayout(camerasLayout)
	, m_dialogParent(dialogParent)
	, m_romaModel(romaModel)
	, m_cylinder(cylinder)
	, m_romaSettings(romaSettings)
{
	m_worker = std::thread(&CameraManager::workerLoop, this);
}

CameraManager::~CameraManager()
{
	shutdown();
}
/// <summary>
/// check is grabbing 
/// </summary>
bool CameraManager::isCapturing() const noexcept
{
	return m_capturing.load();
}
/// <summary>
/// check put on start grabbing
/// </summary>
bool CameraManager::isCaptureStarting() const noexcept
{
	return m_captureStarting.load();
}

bool CameraManager::isBusy() const noexcept
{
	return m_pendingJobs.load() > 0;
}

void CameraManager::enqueue(Job job)
{
	{
		std::lock_guard lock(m_jobMutex);
		if (m_workerStopping)
		{
			return;
		}
		m_jobs.push_back(std::move(job));
		m_pendingJobs.fetch_add(1);
	}
	m_jobReady.notify_one();
}

void CameraManager::finishJob()
{
	m_pendingJobs.fetch_sub(1);
}

void CameraManager::workerLoop()
{
	while (true)
	{
		Job job;
		{
			std::unique_lock lock(m_jobMutex);
			m_jobReady.wait(lock, [this] { return m_workerStopping || !m_jobs.empty(); });
			if (m_jobs.empty())
			{
				return;
			}
			job = std::move(m_jobs.front());
			m_jobs.pop_front();
		}

		if (job.type == JobType::Discover)
		{
			QString errorMessage;
			auto cameras = enumerateCameras(&errorMessage);
			QMetaObject::invokeMethod(this, [this, cameras = std::move(cameras), errorMessage]() mutable
			{
				applyDiscovery(std::move(cameras), errorMessage);
			}, Qt::QueuedConnection);
		}
		else if (job.type == JobType::StartCapture)
		{
			const bool started = startCaptureBlocking();
			QMetaObject::invokeMethod(this, [this, started]
			{
				applyCaptureStart(started);
			}, Qt::QueuedConnection);
		}
		else
		{
			QString errorMessage;
			auto cameras = enumerateCameras(&errorMessage);
			const std::string selectedCameraId = job.selectedCameraId;
			QMetaObject::invokeMethod(this,
				[this, selectedCameraId, cameras = std::move(cameras), errorMessage]() mutable
				{
					applyAssignmentDiscovery(selectedCameraId, std::move(cameras), errorMessage);
				}, Qt::QueuedConnection);
		}
	}
}

std::vector<camera_sdk::CameraDescriptor> CameraManager::enumerateCameras(QString* errorMessage)
{
	try
	{
		auto provider = camera_sdk::makeMvsCameraProvider();
		return provider->enumerate();
	}
	catch (const std::exception& exception)
	{
		if (errorMessage != nullptr)
		{
			*errorMessage = QString::fromUtf8(exception.what());
		}
		return {};
	}
}

void CameraManager::loadAndShowCameras()
{
	LOG_MESSAGE(tr("Discovering cameras"), LOG_STANDARD);
	enqueue({JobType::Discover, {}});
}

void CameraManager::startCapture()
{
	if (isCapturing())
	{
		qWarning() << "Camera capture is already running.";
		emit captureStartFinished(false);
		return;
	}

	m_captureStarting.store(true);
	LOG_MESSAGE(tr("Starting camera capture"), LOG_STANDARD);
	enqueue({JobType::StartCapture, {}});
}

void CameraManager::stopCapture()
{
	stopCaptureDevices();

	for (const std::string& cameraId : m_capturingCameraIds)
	{
		updateCameraCaptureStatus(cameraId, false);
	}
	m_capturingCameraIds.clear();
	m_capturing.store(false);
}

void CameraManager::stopCaptureDevices()
{
	if (m_captureActive)
	{
		m_captureActive->store(false);
	}

	for (const std::unique_ptr<camera_sdk::ICamera>& camera : m_captureCameras)
	{
		try
		{
			if (camera->isGrabbing())
			{
				camera->stopGrabbing();
			}
		}
		catch (const std::exception& exception)
		{
			qWarning().noquote() << "Failed to stop camera grabbing:" << exception.what();
		}
	}

	if (m_frameProcessor)
	{
		m_frameProcessor->stop();
		m_frameProcessor.reset();
	}

	for (const std::unique_ptr<camera_sdk::ICamera>& camera : m_captureCameras)
	{
		try
		{
			if (camera->isOpen())
			{
				camera->close();
			}
		}
		catch (const std::exception& exception)
		{
			qWarning().noquote() << "Failed to close camera:" << exception.what();
		}
	}
	const bool wasCapturing = !m_captureCameras.empty();
	m_captureCameras.clear();
	m_frameBuffer.reset();
	m_captureActive.reset();
	m_capturing.store(false);

	if (wasCapturing)
	{
		LOG_MESSAGE(QStringLiteral("Camera capture stopped"), LOG_STANDARD);
	}
}

void CameraManager::shutdown()
{
	m_acceptUiUpdates.store(false);
	{
		std::lock_guard lock(m_jobMutex);
		m_workerStopping = true;
	}
	m_jobReady.notify_all();
	if (m_worker.joinable())
	{
		m_worker.join();
	}
	stopCapture();
}

bool CameraManager::startCaptureBlocking()
{
	if (isCapturing())
	{
		qWarning() << "Camera capture is already running.";
		return false;
	}

	std::unordered_set<std::string> assignedCameraIds;
	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		if (!calibration.cameraId().empty())
		{
			assignedCameraIds.insert(calibration.cameraId());
		}
	}
	if (assignedCameraIds.empty())
	{
		qWarning() << "Cannot start capture: no cameras are assigned to calibrations.";
		return false;
	}

	std::unique_ptr<camera_sdk::ICameraProvider> provider;
	std::vector<camera_sdk::CameraDescriptor> availableCameras;
	try
	{
		provider = camera_sdk::makeMvsCameraProvider();
		availableCameras = provider->enumerate();
	}
	catch (const std::exception& exception)
	{
		qCritical().noquote() << "Cannot enumerate cameras for capture:" << exception.what();
		return false;
	}

	std::vector<camera_sdk::CameraDescriptor> selectedCameras;
	for (const std::string& assignedCameraId : assignedCameraIds)
	{
		const auto camera = std::find_if(availableCameras.begin(), availableCameras.end(),
			[&assignedCameraId](const camera_sdk::CameraDescriptor& descriptor)
			{
				return descriptor.id == assignedCameraId;
			});
		if (camera == availableCameras.end())
		{
			qWarning().noquote() << "Assigned camera is unavailable:" << QString::fromStdString(assignedCameraId);
			continue;
		}
		selectedCameras.push_back(*camera);
	}
	if (selectedCameras.empty())
	{
		qWarning() << "Cannot start capture: none of the assigned cameras are available.";
		return false;
	}

	std::vector<FrameProcessor::StereoPair> pairs;
	std::vector<const geometry::CameraCalibration*> assignedCalibrations;
	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		if (!calibration.cameraId().empty())
		{
			assignedCalibrations.push_back(&calibration);
		}
	}
	for (std::size_t index = 0; index + 1 < assignedCalibrations.size(); index += 2)
	{
		pairs.push_back(FrameProcessor::StereoPair{
			assignedCalibrations[index]->cameraId(),
			assignedCalibrations[index + 1]->cameraId(),
			*assignedCalibrations[index],
			*assignedCalibrations[index + 1]});
	}

	m_frameBuffer = std::make_shared<FrameBuffer>();
	const QString outputDirectory = QDir(QCoreApplication::applicationDirPath())
		.filePath(QStringLiteral("output"));
	m_frameProcessor = std::make_unique<FrameProcessor>(
		m_frameBuffer, outputDirectory, &m_romaModel, std::move(pairs), m_cylinder, m_romaSettings);
	if (!m_frameProcessor->start())
	{
		m_frameProcessor.reset();
		m_frameBuffer.reset();
		return false;
	}

	m_captureActive = std::make_shared<std::atomic_bool>(true);
	const std::shared_ptr<std::atomic_bool> overflowWarningLogged =
		std::make_shared<std::atomic_bool>(false);
	for (const camera_sdk::CameraDescriptor& descriptor : selectedCameras)
	{
		try
		{
			auto camera = provider->open(descriptor);
			const std::string cameraId = descriptor.id;
			const std::shared_ptr<FrameBuffer> frameBuffer = m_frameBuffer;
			const std::shared_ptr<std::atomic_bool> captureActive = m_captureActive;
			camera_sdk::ICamera* cameraHandle = camera.get();
			camera->startGrabbing(
				[frameBuffer, captureActive, overflowWarningLogged, cameraId, cameraHandle](camera_sdk::ImageFrame frame)
				{
					if (!captureActive->load())
					{
						return;
					}
					if (!frameBuffer->push({cameraId, std::move(frame), cameraHandle}))
					{
						bool expected = false;
						if (captureActive->load() &&
							overflowWarningLogged->compare_exchange_strong(expected, true))
						{
							qWarning() << "Frame buffer is full; subsequent incoming frames may be dropped.";
						}
					}
				},
				[cameraId](const std::string& error)
				{
					qCritical().noquote() << "Camera capture error for"
						<< QString::fromStdString(cameraId) << ":" << QString::fromStdString(error);
				});
			m_captureCameras.push_back(std::move(camera));
			m_capturingCameraIds.insert(cameraId);
			LOG_MESSAGE(QStringLiteral("Started capture from camera '%1'")
				.arg(QString::fromStdString(cameraId)), LOG_STANDARD);
		}
		catch (const std::exception& exception)
		{
			qCritical().noquote() << "Cannot start capture from camera"
				<< QString::fromStdString(descriptor.id) << ":" << exception.what();
		}
	}

	if (m_captureCameras.empty())
	{
		stopCaptureDevices();
		return false;
	}

	m_capturing.store(true);
	LOG_MESSAGE(QStringLiteral("Capture started for %1 camera(s)").arg(m_captureCameras.size()), LOG_STANDARD);
	return true;
}

void CameraManager::applyDiscovery(std::vector<camera_sdk::CameraDescriptor> cameras, QString errorMessage)
{
	if (m_acceptUiUpdates.load())
	{
		if (!errorMessage.isEmpty())
		{
			QMessageBox::warning(m_dialogParent, tr("Camera discovery failed"), errorMessage);
		}
		m_discoveredCameras = cameras;
		refreshCameraWidgets(m_discoveredCameras);
		emit discoveryFinished();
	}
	finishJob();
}

void CameraManager::applyCaptureStart(bool started)
{
	if (m_acceptUiUpdates.load())
	{
		if (started)
		{
			for (const std::string& cameraId : m_capturingCameraIds)
			{
				updateCameraCaptureStatus(cameraId, true);
			}
		}
		m_captureStarting.store(false);
		emit captureStartFinished(started);
	}
	else
	{
		m_captureStarting.store(false);
	}
	finishJob();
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
	if (isCapturing() || isCaptureStarting())
	{
		QMessageBox::information(m_dialogParent, tr("Camera assignment locked"),
			tr("Stop camera capture before changing camera assignments."));
		return;
	}
	LOG_MESSAGE(tr("Discovering cameras for assignment"), LOG_STANDARD);
	enqueue({JobType::OpenAssignment, std::move(selectedCameraId)});
}

void CameraManager::applyAssignmentDiscovery(std::string selectedCameraId,
	std::vector<camera_sdk::CameraDescriptor> cameras, QString errorMessage)
{
	if (m_acceptUiUpdates.load())
	{
		if (!errorMessage.isEmpty())
		{
			QMessageBox::critical(m_dialogParent, tr("Camera discovery failed"), errorMessage);
		}
		else if (isCapturing() || isCaptureStarting())
		{
			QMessageBox::information(m_dialogParent, tr("Camera assignment locked"),
				tr("Stop camera capture before changing camera assignments."));
		}
		else
		{
			m_discoveredCameras = cameras;
			showAssignmentDialog(std::move(selectedCameraId), std::move(cameras));
		}
	}
	finishJob();
}

void CameraManager::showAssignmentDialog(std::string selectedCameraId,
	std::vector<camera_sdk::CameraDescriptor> cameras)
{
	const bool editingExistingCamera = !selectedCameraId.empty();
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
		QMessageBox::information(m_dialogParent, tr("No cameras found"),
			tr("No supported cameras were found. Check the camera connection and try again."));
		return;
	}
	if (!editingExistingCamera && dialogCameras.size() < 2)
	{
		QMessageBox::information(m_dialogParent, tr("Not enough cameras"),
			tr("Two cameras are required to add a left and right pair."));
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
			QMessageBox::critical(m_dialogParent, tr("Settings error"),
				QString::fromUtf8(exception.what()));
			return;
		}
		LOG_MESSAGE(tr("Removed camera assignment for camera '%1'")
			.arg(QString::fromStdString(cameraIdToDelete)), LOG_STANDARD);
		refreshCameraWidgets(cameras);
		return;
	}
	if (dialogResult != QDialog::Accepted)
	{
		return;
	}

	const auto findCamera = [&dialogCameras](const std::string& cameraId)
	{
		return std::find_if(dialogCameras.begin(), dialogCameras.end(),
			[&cameraId](const camera_sdk::CameraDescriptor& camera) { return camera.id == cameraId; });
	};
	const auto findCalibration = [this](const std::string& calibrationId)
	{
		return std::find_if(m_calibrations.begin(), m_calibrations.end(),
			[&calibrationId](const geometry::CameraCalibration& calibration)
			{
				return calibration.id() == calibrationId;
			});
	};
	const auto assignCamera = [this, &dialogCameras, &findCamera, &findCalibration](
		const std::string& cameraId, const std::string& calibrationId)
	{
		const auto selectedCamera = findCamera(cameraId);
		const auto selectedCalibration = findCalibration(calibrationId);
		if (selectedCamera == dialogCameras.end() || selectedCalibration == m_calibrations.end())
		{
			return false;
		}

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
		return true;
	};

	const std::string leftCameraId = dialog.selectedCameraId();
	const std::string leftCalibrationId = dialog.selectedCalibrationId();
	const std::string rightCameraId = dialog.selectedRightCameraId();
	const std::string rightCalibrationId = dialog.selectedRightCalibrationId();
	if (findCamera(leftCameraId) == dialogCameras.end() ||
		findCalibration(leftCalibrationId) == m_calibrations.end() ||
		(!editingExistingCamera &&
			(findCamera(rightCameraId) == dialogCameras.end() ||
				findCalibration(rightCalibrationId) == m_calibrations.end() ||
				leftCameraId == rightCameraId ||
				leftCalibrationId == rightCalibrationId)))
	{
		QMessageBox::critical(m_dialogParent, tr("Camera assignment failed"),
			tr("The selected camera or calibration is no longer available."));
		return;
	}

	const std::vector<geometry::CameraCalibration> previousCalibrations = m_calibrations;
	if (!assignCamera(leftCameraId, leftCalibrationId) ||
		(!editingExistingCamera && !assignCamera(rightCameraId, rightCalibrationId)))
	{
		m_calibrations = previousCalibrations;
		QMessageBox::critical(m_dialogParent, tr("Camera assignment failed"),
			tr("The selected camera or calibration is no longer available."));
		return;
	}
	if (!editingExistingCamera)
	{
		const auto leftCalibration = findCalibration(leftCalibrationId);
		const auto rightCalibration = findCalibration(rightCalibrationId);
		if (leftCalibration > rightCalibration)
		{
			std::iter_swap(leftCalibration, rightCalibration);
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
		QMessageBox::critical(m_dialogParent, tr("Settings error"),
			QString::fromUtf8(exception.what()));
		return;
	}

	const auto leftCamera = findCamera(leftCameraId);
	const auto leftCalibration = findCalibration(leftCalibrationId);
	const QString leftCameraName = QString::fromStdString(leftCamera->userDefinedName.empty()
		? leftCamera->id : leftCamera->userDefinedName);
	const QString leftCalibrationName = QString::fromStdString(leftCalibration->name());
	if (editingExistingCamera)
	{
		LOG_MESSAGE(tr("Updated assignment: camera '%1' -> calibration '%2'")
			.arg(leftCameraName, leftCalibrationName), LOG_STANDARD);
	}
	else
	{
		const auto rightCamera = findCamera(rightCameraId);
		const auto rightCalibration = findCalibration(rightCalibrationId);
		const QString rightCameraName = QString::fromStdString(rightCamera->userDefinedName.empty()
			? rightCamera->id : rightCamera->userDefinedName);
		const QString rightCalibrationName = QString::fromStdString(rightCalibration->name());
		LOG_MESSAGE(tr("Added cameras '%1' -> '%2', '%3' -> '%4'")
			.arg(leftCameraName, leftCalibrationName, rightCameraName, rightCalibrationName),
			LOG_STANDARD);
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

	int index = 0;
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
			calibration.name(), available, m_capturingCameraIds.contains(calibration.cameraId()),
			m_camerasLayout->parentWidget());
		QObject::connect(cameraWidget, &CameraWidget::editRequested, this,
			[this](const QString& id) { editCameraAssignment(id); }, Qt::QueuedConnection);
		m_camerasLayout->addWidget(cameraWidget, index / 2, index % 2, Qt::AlignLeft | Qt::AlignTop);
		++index;
	}
}

void CameraManager::updateCameraCaptureStatus(const std::string& cameraId, bool capturing)
{
	if (!m_camerasLayout)
	{
		return;
	}

	for (int index = 0; index < m_camerasLayout->count(); ++index)
	{
		QLayoutItem* item = m_camerasLayout->itemAt(index);
		auto* cameraWidget = item ? qobject_cast<CameraWidget*>(item->widget()) : nullptr;
		if (cameraWidget && cameraWidget->cameraId() == cameraId)
		{
			cameraWidget->setCapturing(capturing);
		}
	}
}
