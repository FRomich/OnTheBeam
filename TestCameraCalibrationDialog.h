#pragma once

#include "CameraCalibration.h"

#include <QDialog>

#include <memory>
#include <vector>

namespace Ui
{
	class TestCameraCalibrationDialog;
}

class TestCameraCalibrationDialog : public QDialog
{
	Q_OBJECT

public:
	explicit TestCameraCalibrationDialog(std::vector<geometry::CameraCalibration>& cameraCalibrations,
		QWidget* parent = nullptr);
	~TestCameraCalibrationDialog() override;

private:
	std::unique_ptr<Ui::TestCameraCalibrationDialog> ui;
	std::vector<geometry::CameraCalibration>& m_cameraCalibrations;
};
