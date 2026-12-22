#pragma once

#include "CameraCalibration.h"
#include "Point3D.h"

#include <Eigen/Core>

namespace geometry
{
	class StereoTriangulator
	{
	public:
		static Point3D triangulate(const CameraCalibration& firstCamera, const Eigen::Vector2d& firstPixel,
			const CameraCalibration& secondCamera, const Eigen::Vector2d& secondPixel);
		static bool tryTriangulate(const CameraCalibration& firstCamera, const Eigen::Vector2d& firstPixel,
			const CameraCalibration& secondCamera, const Eigen::Vector2d& secondPixel, Point3D& point);
	};
}
