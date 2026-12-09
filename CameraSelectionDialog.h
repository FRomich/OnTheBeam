#pragma once

#include "CameraCalibration.h"

#include <QDialog>

#include <optional>
#include <vector>

namespace Ui
{
	class CameraSelectionDialog;
}

class CameraSelectionDialog : public QDialog
{
	Q_OBJECT

public:
	explicit CameraSelectionDialog(const std::vector<geometry::CameraCalibration>& cameraCalibrations,
		QWidget* parent = nullptr);
	~CameraSelectionDialog() override;

	std::optional<std::size_t> selectedCameraIndex() const;

private:
	void exportSelectedCalibration();
	void updateSelectedCameraDetails(int row);

	Ui::CameraSelectionDialog* ui;
	const std::vector<geometry::CameraCalibration>& m_cameraCalibrations;
};
