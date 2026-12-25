#include "CaptureSession.h"

#include "CameraDeviceService.h"
#include "FrameBuffer.h"
#include "FrameProcessor.h"
#include "MessageLog.h"
#include "TensorRTModel.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>

#include <algorithm>
#include <exception>
#include <utility>

namespace
{
	constexpr std::uint32_t undefinedPixelFormat = 0xffffffffu;

	const geometry::CameraCalibration* findCalibrationByCameraId(
		const std::vector<geometry::CameraCalibration>& calibrations,
		const std::string& cameraId)
	{
		const auto calibration = std::find_if(calibrations.begin(), calibrations.end(),
			[&cameraId](const geometry::CameraCalibration& candidate)
			{
				return candidate.cameraId() == cameraId;
			});
		return calibration == calibrations.end() ? nullptr : &*calibration;
	}
}

CaptureSession::CaptureSession(TensorRTModel& romaModel, CameraDeviceService& deviceService)
	: m_romaModel(romaModel)
	, m_deviceService(deviceService)
{
}

CaptureSession::~CaptureSession()
{
	stop();
}

bool CaptureSession::isCapturing() const noexcept
{
	return m_capturing.load();
}

const std::unordered_set<std::string>& CaptureSession::capturingCameraIds() const noexcept
{
	return m_capturingCameraIds;
}

std::uint64_t CaptureSession::cameraFrameCount(const std::string& cameraId) const
{
	const auto frameCount = m_frameCounts.find(cameraId);
	if (frameCount == m_frameCounts.end() || !frameCount->second)
	{
		return 0;
	}
	return frameCount->second->load();
}

bool CaptureSession::validateCameraAgainstCalibration(camera_sdk::ICamera& camera,
	const geometry::CameraCalibration& calibration) const
{
	camera_sdk::CameraStreamSettings settings;
	try
	{
		settings = camera.streamSettings();
	}
	catch (const std::exception& exception)
	{
		qCritical().noquote() << "Cannot read camera stream settings for"
			<< QString::fromStdString(calibration.cameraId()) << ":" << exception.what();
		return false;
	}

	const geometry::CameraResolution& resolution = calibration.resolution();
	if (settings.width != static_cast<std::uint32_t>(resolution.width()) ||
		settings.height != static_cast<std::uint32_t>(resolution.height()) ||
		settings.offsetX != static_cast<std::uint32_t>(resolution.offsetX()) ||
		settings.offsetY != static_cast<std::uint32_t>(resolution.offsetY()))
	{
		qCritical().noquote() << "Camera ROI does not match calibration for"
			<< QString::fromStdString(calibration.cameraId())
			<< ": camera" << settings.width << "x" << settings.height
			<< "offset" << settings.offsetX << settings.offsetY
			<< ", calibration" << resolution.width() << "x" << resolution.height()
			<< "offset" << resolution.offsetX() << resolution.offsetY();
		return false;
	}

	if (settings.pixelFormat == 0 || settings.pixelFormat == undefinedPixelFormat)
	{
		qCritical().noquote() << "Camera pixel format is invalid for"
			<< QString::fromStdString(calibration.cameraId())
			<< ":" << settings.pixelFormat;
		return false;
	}

	return true;
}

bool CaptureSession::start(const std::vector<geometry::CameraCalibration>& calibrations,
	const geometry::BoundingCylinder& cylinder,
	const RoMaSettings& romaSettings,
	FrameCountCallback frameCountCallback)
{
	if (isCapturing())
	{
		qWarning() << "Camera capture is already running.";
		return false;
	}

	std::unordered_set<std::string> assignedCameraIds;
	for (const geometry::CameraCalibration& calibration : calibrations)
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

	std::vector<camera_sdk::CameraDescriptor> availableCameras;
	try
	{
		availableCameras = m_deviceService.enumerate();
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
			qCritical().noquote() << "Assigned camera is unavailable:"
				<< QString::fromStdString(assignedCameraId);
			return false;
		}
		selectedCameras.push_back(*camera);
	}

	std::vector<FrameProcessor::MatchPair> pairs;
	for (const geometry::CameraCalibration& calibration : calibrations)
	{
		if (calibration.cameraId().empty() || calibration.matchCameraId().empty())
		{
			continue;
		}

		const geometry::CameraCalibration* partner =
			findCalibrationByCameraId(calibrations, calibration.matchCameraId());
		if (partner == nullptr || partner->cameraId().empty())
		{
			qCritical().noquote() << "Match camera is not assigned for"
				<< QString::fromStdString(calibration.cameraId());
			return false;
		}
		if (!assignedCameraIds.contains(calibration.cameraId()) ||
			!assignedCameraIds.contains(partner->cameraId()))
		{
			qCritical().noquote() << "Stereo pair is incomplete:"
				<< QString::fromStdString(calibration.cameraId())
				<< QString::fromStdString(partner->cameraId());
			return false;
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
		m_frameBuffer, outputDirectory, &m_romaModel, std::move(pairs), cylinder, romaSettings);
	if (!m_frameProcessor->start())
	{
		m_frameProcessor.reset();
		m_frameBuffer.reset();
		return false;
	}

	m_captureActive = std::make_shared<std::atomic_bool>(true);
	m_frameCounts.clear();
	m_capturingCameraIds.clear();
	const std::shared_ptr<std::atomic_bool> overflowWarningLogged =
		std::make_shared<std::atomic_bool>(false);

	for (const camera_sdk::CameraDescriptor& descriptor : selectedCameras)
	{
		try
		{
			auto camera = m_deviceService.open(descriptor);
			const geometry::CameraCalibration* calibration =
				findCalibrationByCameraId(calibrations, descriptor.id);
			if (calibration == nullptr || !validateCameraAgainstCalibration(*camera, *calibration))
			{
				stop();
				return false;
			}

			const std::string cameraId = descriptor.id;
			const std::shared_ptr<FrameBuffer> frameBuffer = m_frameBuffer;
			const std::shared_ptr<std::atomic_bool> captureActive = m_captureActive;
			auto frameCount = std::make_shared<std::atomic_uint64_t>(0);
			m_frameCounts[cameraId] = frameCount;
			camera_sdk::ICamera* cameraHandle = camera.get();
			camera->startGrabbing(
				[frameBuffer, captureActive, overflowWarningLogged, cameraId, cameraHandle,
					frameCount, frameCountCallback](camera_sdk::ImageFrame frame)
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
					if (frameCountCallback)
					{
						frameCountCallback(cameraId, count);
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
			stop();
			return false;
		}
	}

	if (m_captureCameras.size() != selectedCameras.size())
	{
		stop();
		return false;
	}

	m_capturing.store(true);
	LOG_MESSAGE(QStringLiteral("Capture started for %1 camera(s)").arg(m_captureCameras.size()), LOG_STANDARD);
	return true;
}

void CaptureSession::stop()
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

	const bool wasCapturing = !m_captureCameras.empty() || m_capturing.load();
	m_captureCameras.clear();
	m_frameBuffer.reset();
	m_captureActive.reset();
	m_frameCounts.clear();
	m_capturingCameraIds.clear();
	m_capturing.store(false);

	if (wasCapturing)
	{
		LOG_MESSAGE(QStringLiteral("Camera capture stopped"), LOG_STANDARD);
	}
}
