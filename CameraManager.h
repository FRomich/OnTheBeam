#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"
#include "Settings.h"
#include <CameraSdk/Camera.h>

#include <QObject>
#include <QString>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class CameraDeviceService;
class CaptureSession;
class QGridLayout;
class QWidget;
class TensorRTModel;

class CameraManager final : public QObject
{
	Q_OBJECT

public:
	CameraManager(std::vector<geometry::CameraCalibration>& calibrations,
		QGridLayout* camerasLayout, QWidget* dialogParent,
		TensorRTModel& romaModel, const geometry::BoundingCylinder& cylinder,
		const RoMaSettings& romaSettings);
	~CameraManager() override;

	void loadAndShowCameras();
	void openAddCameraDialog();
	void startCapture();
	void stopCapture();
	void shutdown();
	bool isCapturing() const noexcept;
	bool isCaptureStarting() const noexcept;
	bool isBusy() const noexcept;

signals:
	void captureStartFinished(bool started);
	void discoveryFinished();

private:
	enum class JobType
	{
		Discover,
		StartCapture,
		OpenAssignment
	};

	struct Job
	{
		JobType type = JobType::Discover;
		std::string selectedCameraId;
		std::vector<geometry::CameraCalibration> calibrations;
		geometry::BoundingCylinder cylinder;
		RoMaSettings romaSettings;
	};

	void enqueue(Job job);
	void workerLoop();
	std::vector<camera_sdk::CameraDescriptor> enumerateCameras(QString* errorMessage);
	bool startCaptureBlocking(const Job& job);
	void stopCaptureDevices();
	void applyDiscovery(std::vector<camera_sdk::CameraDescriptor> cameras, QString errorMessage);
	void applyCaptureStart(bool started);
	void applyAssignmentDiscovery(std::string selectedCameraId,
		std::vector<camera_sdk::CameraDescriptor> cameras, QString errorMessage);
	void openCameraAssignmentDialog(std::string selectedCameraId);
	void editCameraAssignment(const QString& cameraId);
	void showAssignmentDialog(std::string selectedCameraId,
		std::vector<camera_sdk::CameraDescriptor> cameras);
	void refreshCameraWidgets(const std::vector<camera_sdk::CameraDescriptor>& cameras);
	void updateCameraCaptureStatus(const std::string& cameraId, bool capturing);
	void updateCameraFrameCount(const std::string& cameraId, std::uint64_t frameCount);
	void clearCameraBinding(geometry::CameraCalibration& calibration);
	void applyCameraMatch(const std::string& cameraId, const std::string& matchCameraId);
	std::string cameraDisplayName(const std::string& cameraId,
		const std::vector<camera_sdk::CameraDescriptor>& cameras) const;
	std::uint64_t cameraFrameCount(const std::string& cameraId) const;
	void finishJob();

	std::vector<geometry::CameraCalibration>& m_calibrations;
	QGridLayout* m_camerasLayout;
	QWidget* m_dialogParent;
	TensorRTModel& m_romaModel;
	const geometry::BoundingCylinder& m_cylinder;
	const RoMaSettings& m_romaSettings;
	std::unique_ptr<CameraDeviceService> m_deviceService;
	std::unique_ptr<CaptureSession> m_captureSession;
	std::vector<camera_sdk::CameraDescriptor> m_discoveredCameras;

	std::mutex m_jobMutex;
	std::condition_variable m_jobReady;
	std::deque<Job> m_jobs;
	std::thread m_worker;
	bool m_workerStopping = false;
	std::atomic_int m_pendingJobs{0};
	std::atomic_bool m_acceptUiUpdates{true};
	/// <summary>
	/// grabbing
	/// </summary>
	std::atomic_bool m_capturing{false};
	/// <summary>
	/// starting grabbing
	/// </summary>
	std::atomic_bool m_captureStarting{false};
};
