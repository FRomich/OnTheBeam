#pragma once

#include "CameraIntrinsics.h"
#include "CameraPose.h"
#include "PlanarPoseEstimator.h"

namespace geometry
{
	class StereoCameraPoseEstimator
	{
	public:
		struct Distances
		{
			double redGreen;
			double redBlue;
			double redOrange;
			double greenBlue;
			double greenOrange;
			double blueOrange;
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
			const PlanarPoseEstimator::ImagePoints& camera1ImagePoints,
			const CameraIntrinsics& camera2Intrinsics,
			const PlanarPoseEstimator::ImagePoints& camera2ImagePoints,
			const Distances& targetDistances,
			const CameraPose& camera1ToWorld);
	};
}
