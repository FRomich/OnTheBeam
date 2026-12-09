#pragma once

#include "CameraIntrinsics.h"

#include <Eigen/Geometry>

#include <array>

namespace geometry
{
	class PlanarPoseEstimator
	{
	public:
		struct Result
		{
			Eigen::Isometry3d cameraFromTarget = Eigen::Isometry3d::Identity();
			double reprojectionRmsPixels = 0.0;
		};

		using PlanarPoints = std::array<Eigen::Vector2d, 4>;
		using ImagePoints = std::array<Eigen::Vector2d, 4>;

		static Result estimate(const CameraIntrinsics& intrinsics,
			const PlanarPoints& targetPoints, const ImagePoints& imagePoints);
	};
}
