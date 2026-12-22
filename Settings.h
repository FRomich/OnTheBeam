#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"

#include <QString>

#include <vector>

struct RoMaSettings
{
	QString mode = QStringLiteral("turbo");
	int maxMatches = 500000;
	float minOverlap = 0.5f;

	bool operator==(const RoMaSettings& other) const noexcept
	{
		return mode == other.mode &&
			maxMatches == other.maxMatches &&
			minOverlap == other.minOverlap;
	}

	bool operator!=(const RoMaSettings& other) const noexcept
	{
		return !(*this == other);
	}
};

namespace settings
{
	class Settings
	{
	public:
		std::vector<geometry::CameraCalibration> loadCameraCalibrations() const;
		void saveCameraCalibrations(const std::vector<geometry::CameraCalibration>& calibrations) const;
		geometry::BoundingCylinder loadBoundingCylinder() const;
		void saveBoundingCylinder(const geometry::BoundingCylinder& cylinder) const;
		RoMaSettings loadRoMaSettings() const;
		void saveRoMaSettings(const RoMaSettings& romaSettings) const;
	};
}
