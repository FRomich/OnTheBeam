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
#include <atomic>
#include <cstdint>
#include <exception>
#include <memory>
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
	if (m_camerasLayout)
	{
		for (int index = 0; index < m_camerasLayout->count(); ++index)
		{
			QLayoutItem* item = m_camerasLayout->itemAt(index);
			auto* cameraWidget = item ? qobject_cast<CameraWidget*>(item->widget()) : nullptr;
			if (cameraWidget)
			{
				cameraWidget->setFrameCount(0);
			}
		}
	}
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
	m_frameCounts.clear();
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

	std::vector<FrameProcessor::MatchPair> pairs;
	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		if (calibration.cameraId().empty() || calibration.matchCameraId().empty())
		{
			continue;
		}

		const auto partner = std::find_if(m_calibrations.begin(), m_calibrations.end(),
			[&calibration](const geometry::CameraCalibration& candidate)
			{
				return candidate.cameraId() == calibration.matchCameraId();
			});
		if (partner == m_calibrations.end() || partner->cameraId().empty())
		{
			continue;
		}

		pairs.push_back(FrameProcessor::MatchPair{
			calibration.cameraId(),
			calibration.matchCameraId(),
			calibration,
			*partner});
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
	m_frameCounts.clear();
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
			auto frameCount = std::make_shared<std::atomic_uint64_t>(0);
			m_frameCounts[cameraId] = frameCount;
			camera_sdk::ICamera* cameraHandle = camera.get();
			camera->startGrabbing(
				[this, frameBuffer, captureActive, overflowWarningLogged, cameraId, cameraHandle, frameCount](
					camera_sdk::ImageFrame frame)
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
					const std::uint64_t count = frameCount->fetch_add(1) + 1;
					QMetaObject::invokeMethod(this, [this, cameraId, count]()
					{
						if (m_acceptUiUpdates.load())
						{
							updateCameraFrameCount(cameraId, count);
						}
					}, Qt::QueuedConnection);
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
				updateCameraFrameCount(cameraId, cameraFrameCount(cameraId));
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
				clearCameraBinding(calibration);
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
	const std::string cameraId = dialog.selectedCameraId();
	const std::string calibrationId = dialog.selectedCalibrationId();
	const std::string matchCameraId = dialog.selectedMatchCameraId();
	if (findCamera(cameraId) == dialogCameras.end() ||
		findCalibration(calibrationId) == m_calibrations.end() ||
		(!matchCameraId.empty() && matchCameraId == cameraId))
	{
		QMessageBox::critical(m_dialogParent, tr("Camera assignment failed"),
			tr("The selected camera or calibration is no longer available."));
		return;
	}
	if (!matchCameraId.empty())
	{
		const auto matchCalibration = std::find_if(m_calibrations.begin(), m_calibrations.end(),
			[&matchCameraId](const geometry::CameraCalibration& calibration)
			{
				return calibration.cameraId() == matchCameraId;
			});
		if (matchCalibration == m_calibrations.end())
		{
			QMessageBox::critical(m_dialogParent, tr("Camera assignment failed"),
				tr("The selected match camera is no longer available."));
			return;
		}
	}

	const std::vector<geometry::CameraCalibration> previousCalibrations = m_calibrations;
	const auto selectedCamera = findCamera(cameraId);
	const auto selectedCalibration = findCalibration(calibrationId);
	for (geometry::CameraCalibration& calibration : m_calibrations)
	{
		if (calibration.cameraId() == cameraId || &calibration == &*selectedCalibration)
		{
			clearCameraBinding(calibration);
		}
	}
	selectedCalibration->setCameraId(cameraId);
	selectedCalibration->setCameraUserDefinedName(selectedCamera->userDefinedName);
	selectedCalibration->setCameraIpAddress(selectedCamera->ipAddress);
	applyCameraMatch(cameraId, matchCameraId);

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

	const QString cameraName = QString::fromStdString(selectedCamera->userDefinedName.empty()
		? selectedCamera->id : selectedCamera->userDefinedName);
	const QString calibrationName = QString::fromStdString(selectedCalibration->name());
	if (editingExistingCamera)
	{
		LOG_MESSAGE(tr("Updated assignment: camera '%1' -> calibration '%2'")
			.arg(cameraName, calibrationName), LOG_STANDARD);
	}
	else
	{
		LOG_MESSAGE(tr("Added camera '%1' -> '%2'")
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
			calibration.name(), cameraDisplayName(calibration.matchCameraId(), cameras), available,
			m_capturingCameraIds.contains(calibration.cameraId()),
			cameraFrameCount(calibration.cameraId()),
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

void CameraManager::updateCameraFrameCount(const std::string& cameraId, std::uint64_t frameCount)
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
			cameraWidget->setFrameCount(frameCount);
		}
	}
}

void CameraManager::clearCameraBinding(geometry::CameraCalibration& calibration)
{
	const std::string cameraId = calibration.cameraId();
	calibration.setCameraId({});
	calibration.setCameraUserDefinedName({});
	calibration.setCameraIpAddress({});
	calibration.setMatchCameraId({});

	if (cameraId.empty())
	{
		return;
	}

	for (geometry::CameraCalibration& other : m_calibrations)
	{
		if (other.matchCameraId() == cameraId)
		{
			other.setMatchCameraId({});
		}
	}
}

void CameraManager::applyCameraMatch(const std::string& cameraId, const std::string& matchCameraId)
{
	const auto findByCameraId = [this](const std::string& id)
	{
		return std::find_if(m_calibrations.begin(), m_calibrations.end(),
			[&id](const geometry::CameraCalibration& calibration)
			{
				return calibration.cameraId() == id;
			});
	};

	const auto current = findByCameraId(cameraId);
	if (current == m_calibrations.end())
	{
		return;
	}

	if (matchCameraId.empty())
	{
		current->setMatchCameraId({});
		return;
	}

	const auto partner = findByCameraId(matchCameraId);
	if (partner == m_calibrations.end())
	{
		current->setMatchCameraId({});
		return;
	}

	current->setMatchCameraId(matchCameraId);
}

std::string CameraManager::cameraDisplayName(const std::string& cameraId,
	const std::vector<camera_sdk::CameraDescriptor>& cameras) const
{
	if (cameraId.empty())
	{
		return {};
	}

	const auto discovered = std::find_if(cameras.begin(), cameras.end(),
		[&cameraId](const camera_sdk::CameraDescriptor& descriptor)
		{
			return descriptor.id == cameraId;
		});
	if (discovered != cameras.end() && !discovered->userDefinedName.empty())
	{
		return discovered->userDefinedName;
	}

	const auto calibration = std::find_if(m_calibrations.begin(), m_calibrations.end(),
		[&cameraId](const geometry::CameraCalibration& candidate)
		{
			return candidate.cameraId() == cameraId;
		});
	if (calibration != m_calibrations.end() && !calibration->cameraUserDefinedName().empty())
	{
		return calibration->cameraUserDefinedName();
	}
	return cameraId;
}

std::uint64_t CameraManager::cameraFrameCount(const std::string& cameraId) const
{
	const auto frameCount = m_frameCounts.find(cameraId);
	if (frameCount == m_frameCounts.end() || !frameCount->second)
	{
		return 0;
	}
	return frameCount->second->load();
}
