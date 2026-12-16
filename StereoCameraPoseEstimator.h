#pragma once

#include "CameraIntrinsics.h"
#include "CameraPose.h"

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <array>

namespace geometry
{
	class StereoCameraPoseEstimator
	{
	public:
		using ImagePoints = std::array<Eigen::Vector2d, 4>;

		struct Distances
		{
			double redGreen;
			double redBlue;
			double redOrange;
			double greenBlue;
			double greenOrange;
			double blueOrange;
		};

		struct PoseEstimate
		{
			Eigen::Isometry3d cameraFromTarget = Eigen::Isometry3d::Identity();
			double reprojectionRmsPixels = 0.0;
		};

		struct Result
		{
			CameraPose camera2ToCamera1;
			CameraPose camera2ToWorld;
			double camera1ReprojectionRmsPixels;
			double camera2ReprojectionRmsPixels;
			double combinedReprojectionRmsPixels;
		};

		static Result estimate(
			const CameraIntrinsics& camera1Intrinsics,
			const ImagePoints& camera1ImagePoints,
			const CameraIntrinsics& camera2Intrinsics,
			const ImagePoints& camera2ImagePoints,
			const Distances& targetDistances,
			const CameraPose& camera1ToWorld);
	};
}
