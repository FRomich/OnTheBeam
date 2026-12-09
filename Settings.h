#pragma once

#include "CameraCalibration.h"

#include <vector>

namespace settings
{
	class Settings
	{
	public:
		std::vector<geometry::CameraCalibration> loadCameraCalibrations() const;
		void saveCameraCalibrations(const std::vector<geometry::CameraCalibration>& calibrations) const;
	};
}
