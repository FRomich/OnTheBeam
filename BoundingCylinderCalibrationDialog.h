#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"

#include <QDialog>

#include <QString>

#include <array>
#include <memory>
#include <optional>
#include <vector>

class CameraImageView;
class QDoubleSpinBox;

namespace Ui
{
	class BoundingCylinderCalibrationDialog;
}

class BoundingCylinderCalibrationDialog : public QDialog
{
	Q_OBJECT

public:
	explicit BoundingCylinderCalibrationDialog(std::vector<geometry::CameraCalibration>& cameraCalibrations,
		geometry::BoundingCylinder& boundingCylinder, QWidget* parent = nullptr);
	~BoundingCylinderCalibrationDialog() override;

private slots:
	void loadBaseCameraCalibration();
	void loadEstimateCameraCalibration();
	void loadImageBaseCamera();
	void loadImageEstimateCamera();
	void saveBoundingCylinder();

private:
	void updateCoordinates();
	void updateBoundingCylinderAxis();
	void clearCoordinates();
	void clearBoundingCylinderAxis();
	void setPointCoordinates(QDoubleSpinBox* xSpinBox, QDoubleSpinBox* ySpinBox, QDoubleSpinBox* zSpinBox,
		const geometry::Point3D& point);
	void prepareCoordinateSpinBox(QDoubleSpinBox* spinBox);

	std::unique_ptr<Ui::BoundingCylinderCalibrationDialog> ui;
	std::vector<geometry::CameraCalibration>& m_cameraCalibrations;
	geometry::BoundingCylinder& m_boundingCylinder;
	std::optional<geometry::Point3D> m_axisPoint;
	std::optional<geometry::BoundingCylinder::Vector> m_axisDirection;
	std::optional<std::size_t> m_baseCameraCalibrationIndex;
	std::optional<std::size_t> m_estimateCameraCalibrationIndex;
	std::array<CameraImageView*, 2> m_imageViews{};
	QString m_lastCalculationError;
};
