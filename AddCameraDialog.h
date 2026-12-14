#pragma once

#include "CameraCalibration.h"
#include <CameraSdk/Camera.h>

#include <QDialog>

#include <string>
#include <vector>

class QComboBox;
class QDialogButtonBox;
class QLabel;

class AddCameraDialog final : public QDialog
{
	Q_OBJECT

public:
	static constexpr int DeleteRequestedResult = QDialog::Accepted + 1;

	AddCameraDialog(const std::vector<camera_sdk::CameraDescriptor>& cameras,
		const std::vector<geometry::CameraCalibration>& calibrations,
		std::string selectedCameraId = {}, QWidget* parent = nullptr);

	std::string selectedCameraId() const;
	std::string selectedCalibrationId() const;

private:
	void updateAvailableCalibrations();
	void updateAcceptButton();

	const std::vector<camera_sdk::CameraDescriptor>& m_cameras;
	const std::vector<geometry::CameraCalibration>& m_calibrations;
	QComboBox* m_cameraComboBox = nullptr;
	QComboBox* m_calibrationComboBox = nullptr;
	QLabel* m_statusLabel = nullptr;
	QDialogButtonBox* m_buttonBox = nullptr;
	bool m_editMode = false;
};
