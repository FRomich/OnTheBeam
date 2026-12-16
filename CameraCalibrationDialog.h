#pragma once

#include "CameraCalibration.h"

#include <QDialog>
#include <QPoint>
#include <QSize>

#include <array>
#include <memory>
#include <optional>
#include <vector>

class QEvent;
class QDoubleSpinBox;
class QLabel;
class CameraImageCanvas;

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

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	void updatePointMarkers(std::size_t cameraIndex);
	std::array<QDoubleSpinBox*, 8> pointSpinBoxes(std::size_t cameraIndex) const;
	std::array<QLabel*, 12> poseLabels(bool estimateCamera) const;

	std::unique_ptr<Ui::CameraCalibrationDialog> ui;
	std::vector<geometry::CameraCalibration>& m_cameraCalibrations;
	std::optional<std::size_t> m_baseCameraCalibrationIndex;
	std::optional<geometry::CameraPose> m_baseCameraPose;
	std::optional<geometry::CameraPose> m_estimateCameraPose;
	std::array<CameraImageCanvas*, 2> m_imageCanvases{};
};
