#pragma once

#include "CameraCalibration.h"

#include <QDialog>

#include <vector>

namespace Ui
{
	class view3DPoseDialog;
}

class View3DPoseDialog final : public QDialog
{
	Q_OBJECT

public:
	explicit View3DPoseDialog(const std::vector<geometry::CameraCalibration>& cameraCalibrations,
		QWidget* parent = nullptr);
	~View3DPoseDialog() override;

private:
	Ui::view3DPoseDialog* ui;
	std::vector<geometry::CameraCalibration> m_cameraCalibrations;
};
