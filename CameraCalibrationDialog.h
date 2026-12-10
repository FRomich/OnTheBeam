#pragma once

#include "CameraCalibration.h"

#include <QDialog>

#include <optional>
#include <vector>

namespace Ui
{
	class CameraCalibrationDialog;
}

class CameraCalibrationDialog : public QDialog
{
	Q_OBJECT

public:
	explicit CameraCalibrationDialog(std::vector<geometry::CameraCalibration>& cameraCalibrations,
		QWidget* parent = nullptr);
	~CameraCalibrationDialog() override;

private slots:
	void loadBaseCameraCalibration();
	void saveBaseCameraCalibration();
	void loadEstimateCameraCalibration();
	void saveEstimateCameraCalibration();
	void loadBaseCameraIntrinsics();
	void loadEstimateCameraIntrinsics();
	void loadImageBaseCamera();
	void loadImageEstimateCamera();
	void estimateCameraPose();

private:
	Ui::CameraCalibrationDialog* ui;
	std::vector<geometry::CameraCalibration>& m_cameraCalibrations;
	std::optional<std::size_t> m_baseCameraCalibrationIndex;
};
