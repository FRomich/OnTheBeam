#include "CameraCalibrationDialog.h"
#include "ui_CameraCalibrationDialog.h"

CameraCalibrationDialog::CameraCalibrationDialog(QWidget* parent)
	: QDialog(parent)
	, ui(new Ui::CameraCalibrationDialog)
{
	ui->setupUi(this);
}

CameraCalibrationDialog::~CameraCalibrationDialog()
{
	delete ui;
}
