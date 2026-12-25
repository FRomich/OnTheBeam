#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"
#include "Settings.h"
#include <CameraSdk/Camera.h>

#include <QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class FrameBuffer;
class FrameProcessor;
class TensorRTModel;
class CameraDeviceService;

class CaptureSession final
{
public:
	using FrameCountCallback = std::function<void(const std::string& cameraId, std::uint64_t frameCount)>;

	CaptureSession(TensorRTModel& romaModel, CameraDeviceService& deviceService);
	~CaptureSession();

	CaptureSession(const CaptureSession&) = delete;
	CaptureSession& operator=(const CaptureSession&) = delete;

	bool start(const std::vector<geometry::CameraCalibration>& calibrations,
		const geometry::BoundingCylinder& cylinder,
		const RoMaSettings& romaSettings,
		FrameCountCallback frameCountCallback);
	void stop();

	bool isCapturing() const noexcept;
	const std::unordered_set<std::string>& capturingCameraIds() const noexcept;
	std::uint64_t cameraFrameCount(const std::string& cameraId) const;

private:
	bool validateCameraAgainstCalibration(camera_sdk::ICamera& camera,
		const geometry::CameraCalibration& calibration) const;

	TensorRTModel& m_romaModel;
	CameraDeviceService& m_deviceService;
	std::vector<std::unique_ptr<camera_sdk::ICamera>> m_captureCameras;
	std::unordered_set<std::string> m_capturingCameraIds;
	std::unordered_map<std::string, std::shared_ptr<std::atomic_uint64_t>> m_frameCounts;
	std::shared_ptr<FrameBuffer> m_frameBuffer;
	std::unique_ptr<FrameProcessor> m_frameProcessor;
	std::shared_ptr<std::atomic_bool> m_captureActive;
	std::atomic_bool m_capturing{false};
};
