#pragma once

#include "CameraIntrinsics.h"
#include "CameraPose.h"
#include "Point3D.h"
#include "Ray3D.h"

#include <Eigen/Core>

namespace geometry
{
	class CameraProjection
	{
	public:
		static Eigen::Vector2d distort(const CameraIntrinsics& intrinsics, const Eigen::Vector2d& point);
		static Eigen::Vector2d undistort(const CameraIntrinsics& intrinsics, const Eigen::Vector2d& pixel);
		static Ray3D worldRay(const CameraIntrinsics& intrinsics, const CameraPose& cameraToWorld,
			const Eigen::Vector2d& pixel);
	};
}
