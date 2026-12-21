#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"
#include "Point3D.h"
#include "RoMaMatcher.h"

#include <QImage>
#include <QString>

#include <cstddef>
#include <vector>

namespace roma
{
	struct ColoredPoint
	{
		geometry::Point3D point;
		int red = 0;
		int green = 0;
		int blue = 0;
	};

	std::vector<ColoredPoint> buildCloud(
		const geometry::CameraCalibration& calibrationA,
		const geometry::CameraCalibration& calibrationB,
		const std::vector<Match2D>& matches,
		const QImage& colorImageA,
		const geometry::BoundingCylinder& cylinder,
		std::size_t* failedCount = nullptr,
		std::size_t* outsideCylinderCount = nullptr);

	void saveXyz(const QString& path, const std::vector<ColoredPoint>& points);
}
