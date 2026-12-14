#pragma once

#include "CameraCalibration.h"

#include <QMainWindow>

#include <memory>
#include <vector>

namespace Ui
{
	class MainWindow;
}

class CameraManager;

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
	void openAddCameraDialog();

private:
	void initialization();

	Ui::MainWindow* ui;
	std::vector<geometry::CameraCalibration> m_cameraCalibrations;
	std::unique_ptr<CameraManager> m_cameraManager;
};