#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"
#include "Settings.h"

#include <QDialog>
#include <QImage>
#include <QString>

#include <memory>
#include <vector>

class QLineEdit;
class TensorRTModel;

namespace Ui
{
	class RoMaDialog;
}

class RoMaDialog final : public QDialog
{
	Q_OBJECT

public:
	RoMaDialog(TensorRTModel& model,
		RoMaSettings& romaSettings,
		const std::vector<geometry::CameraCalibration>& calibrations,
		const geometry::BoundingCylinder& cylinder,
		bool allowModelReload,
		QWidget* parent = nullptr);
	~RoMaDialog() override;

private slots:
	void choosePhotoA();
	void choosePhotoB();
	void applyMode(int index);
	void saveSettings();
	void exportXyz();
	void updateExportButton();

private:
	bool choosePhoto(QLineEdit* pathEdit, QImage& image, const QString& title);
	void restoreSavedSettings();
	RoMaSettings currentFormSettings() const;
	bool formMatchesSavedSettings() const;
	int currentInputSize() const;
	bool loadModeEngine(const QString& mode);

	std::unique_ptr<Ui::RoMaDialog> ui;
	TensorRTModel& m_model;
	RoMaSettings& m_romaSettings;
	const std::vector<geometry::CameraCalibration>& m_calibrations;
	geometry::BoundingCylinder m_cylinder;
	bool m_allowModelReload = true;
	int m_modeIndex = 0;

	QImage m_imageA;
	QImage m_imageB;
};
