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

	void forceConsoleDisplay();

protected:
	void hideEvent(QHideEvent* event) override;
	void showEvent(QShowEvent* event) override;

private slots:
	void openCameraCalibrationDialog();
	void openCameraView3DPoseDialog();
	void openBoundingCylinderCalibrationDialog();
	void openNeuroEngineConfigurationDialog();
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
	void commitCameraCalibrationChanges(
		const std::vector<geometry::CameraCalibration>& previousCalibrations);


	std::unique_ptr<Ui::MainWindow> ui;
	std::vector<geometry::CameraCalibration> m_cameraCalibrations;
	geometry::BoundingCylinder m_boundingCylinder;
	RoMaSettings m_romaSettings;
	std::unique_ptr<TensorRTModel> m_romaModel;
	std::unique_ptr<CameraManager> m_cameraManager;
	MessageLog* m_messageLog = nullptr;
};
