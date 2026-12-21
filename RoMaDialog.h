#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"

#include <QDialog>
#include <QImage>
#include <QString>

#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class TensorRTModel;

class RoMaDialog final : public QDialog
{
	Q_OBJECT

public:
	RoMaDialog(TensorRTModel& model,
		const std::vector<geometry::CameraCalibration>& calibrations,
		const geometry::BoundingCylinder& cylinder,
		QWidget* parent = nullptr);

private:
	void choosePhotoA();
	void choosePhotoB();
	void exportXyz();
	void updateExportButton();
	bool choosePhoto(QLineEdit* pathEdit, QImage& image, const QString& title);

	TensorRTModel& m_model;
	const std::vector<geometry::CameraCalibration>& m_calibrations;
	geometry::BoundingCylinder m_cylinder;

	QLineEdit* m_photoAPath = nullptr;
	QLineEdit* m_photoBPath = nullptr;
	QComboBox* m_calibrationAComboBox = nullptr;
	QComboBox* m_calibrationBComboBox = nullptr;
	QLabel* m_timeLabel = nullptr;
	QLabel* m_statusLabel = nullptr;
	QPushButton* m_exportButton = nullptr;

	QImage m_imageA;
	QImage m_imageB;
};
