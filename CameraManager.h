#pragma once

#include "CameraCalibration.h"
#include <CameraSdk/Camera.h>

#include <QString>
#include <string>
#include <vector>

class QBoxLayout;
class QWidget;

class CameraManager final
{
public:
	CameraManager(std::vector<geometry::CameraCalibration>& calibrations,
		QBoxLayout* camerasLayout, QWidget* dialogParent);

	void loadAndShowCameras();
	void openAddCameraDialog();

private:
	void openCameraAssignmentDialog(std::string selectedCameraId);
	void editCameraAssignment(const QString& cameraId);
	void refreshCameraWidgets(const std::vector<camera_sdk::CameraDescriptor>& cameras);

	std::vector<geometry::CameraCalibration>& m_calibrations;
	QBoxLayout* m_camerasLayout;
	QWidget* m_dialogParent;
};
