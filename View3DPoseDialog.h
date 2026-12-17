#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"

#include <QDialog>

#include <memory>
#include <vector>

namespace Ui
{
	class View3DPoseDialog;
}

class CameraPoseView;

class View3DPoseDialog final : public QDialog
{
	Q_OBJECT

public:
	explicit View3DPoseDialog(const std::vector<geometry::CameraCalibration>& cameraCalibrations,
		const geometry::BoundingCylinder& boundingCylinder, QWidget* parent = nullptr);
	~View3DPoseDialog() override;

private:
	std::unique_ptr<Ui::View3DPoseDialog> ui;
	CameraPoseView* m_poseView = nullptr;
};
