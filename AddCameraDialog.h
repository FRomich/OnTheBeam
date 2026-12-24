#pragma once

#include "CameraCalibration.h"
#include <CameraSdk/Camera.h>

#include <QDialog>

#include <memory>
#include <string>
#include <vector>

class QComboBox;

namespace Ui
{
	class AddCameraDialog;
}

class AddCameraDialog final : public QDialog
{
	Q_OBJECT

public:
	static constexpr int DeleteRequestedResult = QDialog::Accepted + 1;

	AddCameraDialog(const std::vector<camera_sdk::CameraDescriptor>& cameras,
		const std::vector<geometry::CameraCalibration>& calibrations,
		std::string selectedCameraId = {}, QWidget* parent = nullptr);
	~AddCameraDialog() override;

	std::string selectedCameraId() const;
	std::string selectedCalibrationId() const;
	std::string selectedMatchCameraId() const;

private:
	void fillCameraComboBox();
	void fillMatchComboBox();
	void updateAvailableCalibrations();
	void updateAcceptButton();
	QString cameraDisplayName(const camera_sdk::CameraDescriptor& camera) const;
	QString assignedCameraDisplayName(const geometry::CameraCalibration& calibration) const;
	void fillCalibrationComboBox(QComboBox* comboBox, const QString& cameraId);

	std::unique_ptr<Ui::AddCameraDialog> ui;
	const std::vector<camera_sdk::CameraDescriptor>& m_cameras;
	const std::vector<geometry::CameraCalibration>& m_calibrations;
	std::string m_selectedCameraId;
	bool m_editMode = false;
};
