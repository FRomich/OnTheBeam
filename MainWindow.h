#pragma once

#include "CameraCalibration.h"

#include <QMainWindow>

#include <vector>

namespace Ui
{
	class MainWindow;
}

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	explicit MainWindow(QWidget* parent = nullptr);
	~MainWindow() override;

	const std::vector<geometry::CameraCalibration>& cameraCalibrations() const noexcept;

protected:
	void hideEvent(QHideEvent* event) override;
	void showEvent(QShowEvent* event) override;

private slots:
	void openCameraCalibrationDialog();
	void openCameraView3DPoseDialog();

private:
	void initialization();

	Ui::MainWindow* ui;
	std::vector<geometry::CameraCalibration> m_cameraCalibrations;
};