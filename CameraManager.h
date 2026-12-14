#pragma once

#include "CameraCalibration.h"
#include <CameraSdk/Camera.h>

#include <QString>

#include <atomic>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

class FrameBuffer;
class FrameProcessor;
class QBoxLayout;
class QWidget;

class CameraManager final
{
public:
	CameraManager(std::vector<geometry::CameraCalibration>& calibrations,
		QBoxLayout* camerasLayout, QWidget* dialogParent);
	~CameraManager();

	void loadAndShowCameras();
	void openAddCameraDialog();
	bool startCapture();
	void stopCapture();
	bool isCapturing() const noexcept;

private:
	void openCameraAssignmentDialog(std::string selectedCameraId);
	void editCameraAssignment(const QString& cameraId);
	void refreshCameraWidgets(const std::vector<camera_sdk::CameraDescriptor>& cameras);
	void updateCameraCaptureStatus(const std::string& cameraId, bool capturing);

	std::vector<geometry::CameraCalibration>& m_calibrations;
	QBoxLayout* m_camerasLayout;
	QWidget* m_dialogParent;
	std::vector<std::unique_ptr<camera_sdk::ICamera>> m_captureCameras;
	std::unordered_set<std::string> m_capturingCameraIds;
	std::shared_ptr<FrameBuffer> m_frameBuffer;
	std::unique_ptr<FrameProcessor> m_frameProcessor;
	std::shared_ptr<std::atomic_bool> m_captureActive;
};
