#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"
#include "Settings.h"

#include <QMainWindow>

#include <memory>
#include <vector>

namespace Ui
{
	class MainWindow;
}

class CameraManager;
class MessageLog;
class TensorRTModel;

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	explicit MainWindow(QWidget* parent = nullptr);
	~MainWindow() override;

	const std::vector<geometry::CameraCalibration>& cameraCalibrations() const noexcept;
	void forceConsoleDisplay();

protected:
	void hideEvent(QHideEvent* event) override;
	void showEvent(QShowEvent* event) override;

private slots:
	void openCameraCalibrationDialog();
	void openCameraView3DPoseDialog();
	void openBoundingCylinderCalibrationDialog();
	void openRoMa();
	void openEngineBuildDialog();
	void openAddCameraDialog();
	void onCaptureStartFinished(bool started);

private:
	void initialization();

	void initializeUi();
	void initializeLogging();
	void initializeRoMa();

	void connectSignals();
	
	void setRunActionCapturing(bool capturing);
	void updateAssignmentActions();


	std::unique_ptr<Ui::MainWindow> ui;
	std::vector<geometry::CameraCalibration> m_cameraCalibrations;
	geometry::BoundingCylinder m_boundingCylinder;
	RoMaSettings m_romaSettings;
	std::unique_ptr<CameraManager> m_cameraManager;
	std::unique_ptr<TensorRTModel> m_romaModel;
	MessageLog* m_messageLog = nullptr;
};
