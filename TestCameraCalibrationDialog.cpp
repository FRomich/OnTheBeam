#include "TestCameraCalibrationDialog.h"
#include "ui_TestCameraCalibrationDialog.h"

TestCameraCalibrationDialog::TestCameraCalibrationDialog(
	std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::TestCameraCalibrationDialog>())
	, m_cameraCalibrations(cameraCalibrations)
{
	ui->setupUi(this);
}

TestCameraCalibrationDialog::~TestCameraCalibrationDialog() = default;
