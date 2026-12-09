#pragma once

#include "CameraCalibration.h"

#include <QDialog>

#include <optional>
#include <vector>

namespace Ui
{
	class cameraSelectionDialog;
}

class CameraSelectionDialog : public QDialog
{
	Q_OBJECT

public:
	explicit CameraSelectionDialog(std::vector<geometry::CameraCalibration>& cameraCalibrations,
		QWidget* parent = nullptr);
	~CameraSelectionDialog() override;

	std::optional<std::size_t> selectedCameraIndex() const;

private:
	void deleteSelectedCalibration();
	void importCalibration();
	void exportSelectedCalibration();
	void addCalibrationToTable(std::size_t index);
	void updateSelectedCameraDetails(int row);

	Ui::cameraSelectionDialog* ui;
	std::vector<geometry::CameraCalibration>& m_cameraCalibrations;
};
