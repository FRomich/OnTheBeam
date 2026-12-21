#pragma once

#include "CameraCalibration.h"

#include <QDialog>
#include <QString>

#include <memory>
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
	explicit CameraSelectionDialog(std::vector<geometry::CameraCalibration>& cameraCalibrations,
		QWidget* parent = nullptr);
	~CameraSelectionDialog() override;

	std::optional<std::size_t> selectedCameraIndex() const;
	static std::optional<std::size_t> choose(std::vector<geometry::CameraCalibration>& cameraCalibrations,
		QWidget* parent, const QString& emptySelectionMessage);
	static std::optional<std::size_t> choose(std::vector<geometry::CameraCalibration>& cameraCalibrations,
		QWidget* parent, const QString& emptySelectionMessage, const QString& windowTitle);

private:
	void deleteSelectedCalibration();
	void importCalibration();
	void exportSelectedCalibration();
	void addCalibrationToTable(std::size_t index);
	void updateSelectedCameraDetails(int row);

	std::unique_ptr<Ui::CameraSelectionDialog> ui;
	std::vector<geometry::CameraCalibration>& m_cameraCalibrations;
};
