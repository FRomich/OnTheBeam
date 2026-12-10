#pragma once

#include "CameraCalibration.h"

#include <QDialog>
#include <QPoint>
#include <QSize>

#include <array>
#include <optional>
#include <vector>

class QEvent;
class QLabel;
class QSpinBox;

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
	void movePointMarker(std::size_t cameraIndex, std::size_t pointIndex, const QPoint& imagePosition);
	QPoint imagePosition(std::size_t cameraIndex, const QPoint& labelPosition) const;
	QPoint imagePosition(QObject* watched, const QPoint& eventPosition) const;

	Ui::CameraCalibrationDialog* ui;
	std::vector<geometry::CameraCalibration>& m_cameraCalibrations;
	std::optional<std::size_t> m_baseCameraCalibrationIndex;
	std::array<std::array<QLabel*, 4>, 2> m_pointMarkers{};
	std::array<QSize, 2> m_cameraImageSizes{};
	int m_draggedCamera = -1;
	int m_draggedPoint = -1;
	QPoint m_dragOffset;
};
