#pragma once

#include <QDialog>

namespace Ui
{
	class CameraCalibrationDialog;
}

class CameraCalibrationDialog : public QDialog
{
	Q_OBJECT

public:
	explicit CameraCalibrationDialog(QWidget* parent = nullptr);
	~CameraCalibrationDialog() override;

private:
	Ui::CameraCalibrationDialog* ui;
};
