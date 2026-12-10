#include "StereoCameraPoseEstimator.h"

#include <Eigen/Eigenvalues>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace
{
	geometry::PlanarPoseEstimator::PlanarPoints buildTargetPoints(
		const geometry::StereoCameraPoseEstimator::Distances& distances)
	{
		const std::array<double, 6> lengths{
			distances.redGreen,
			distances.redBlue,
			distances.redOrange,
			distances.greenBlue,
			distances.greenOrange,
			distances.blueOrange};
		if (std::any_of(lengths.begin(), lengths.end(),
			[](double distance) { return !std::isfinite(distance) || distance <= 0.0; }))
		{
			throw std::invalid_argument("All six target distances must be finite and greater than zero.");
		}

		Eigen::Matrix4d squaredDistances = Eigen::Matrix4d::Zero();
		const std::array<std::array<std::size_t, 2>, 6> pairs{{
			{{0, 1}}, {{0, 2}}, {{0, 3}}, {{1, 2}}, {{1, 3}}, {{2, 3}}}};
		for (std::size_t index = 0; index < pairs.size(); ++index)
		{
			const auto [first, second] = pairs[index];
			const double squaredDistance = lengths[index] * lengths[index];
			squaredDistances(static_cast<Eigen::Index>(first), static_cast<Eigen::Index>(second)) = squaredDistance;
			squaredDistances(static_cast<Eigen::Index>(second), static_cast<Eigen::Index>(first)) = squaredDistance;
		}

		const Eigen::Matrix4d centering = Eigen::Matrix4d::Identity() - Eigen::Matrix4d::Constant(0.25);
		const Eigen::Matrix4d gram = -0.5 * centering * squaredDistances * centering;
		const Eigen::SelfAdjointEigenSolver<Eigen::Matrix4d> solver(gram);
		if (solver.info() != Eigen::Success || !solver.eigenvalues().allFinite() ||
			!solver.eigenvectors().allFinite())
		{
			throw std::runtime_error("Failed to reconstruct the target geometry from its distances.");
		}

		const Eigen::Vector4d eigenvalues = solver.eigenvalues();
		const double largestEigenvalue = eigenvalues(3);
		if (largestEigenvalue <= 1e-12 || eigenvalues(2) <= largestEigenvalue * 1e-10)
		{
			throw std::invalid_argument("The four target points must form a non-degenerate plane.");
		}

		Eigen::Matrix<double, 4, 2> coordinates;
		coordinates.col(0) = solver.eigenvectors().col(3) * std::sqrt(largestEigenvalue);
		coordinates.col(1) = solver.eigenvectors().col(2) * std::sqrt(eigenvalues(2));

		double maximumDistanceError = 0.0;
		double scale = 0.0;
		for (std::size_t index = 0; index < lengths.size(); ++index)
		{
			const auto [first, second] = pairs[index];
			const double reconstructed = (coordinates.row(static_cast<Eigen::Index>(first)) -
				coordinates.row(static_cast<Eigen::Index>(second))).norm();
			maximumDistanceError = std::max(maximumDistanceError, std::abs(reconstructed - lengths[index]));
			scale = std::max(scale, lengths[index]);
		}
		if (maximumDistanceError > std::max(1.0, scale * 0.01))
		{
			throw std::invalid_argument("The six distances are inconsistent with a planar target.");
		}

		geometry::PlanarPoseEstimator::PlanarPoints targetPoints;
		for (std::size_t index = 0; index < targetPoints.size(); ++index)
		{
			targetPoints[index] = coordinates.row(static_cast<Eigen::Index>(index)).transpose();
		}
		return targetPoints;
	}
}

geometry::StereoCameraPoseEstimator::Result geometry::StereoCameraPoseEstimator::estimate(
	const CameraIntrinsics& camera1Intrinsics,
	const PlanarPoseEstimator::ImagePoints& camera1ImagePoints,
	const CameraIntrinsics& camera2Intrinsics,
	const PlanarPoseEstimator::ImagePoints& camera2ImagePoints,
	const Distances& targetDistances,
	const CameraPose& camera1ToWorld)
{
	const PlanarPoseEstimator::PlanarPoints targetPoints = buildTargetPoints(targetDistances);
	const PlanarPoseEstimator::Result camera1TargetPose =
		PlanarPoseEstimator::estimate(camera1Intrinsics, targetPoints, camera1ImagePoints);
	const PlanarPoseEstimator::Result camera2TargetPose =
		PlanarPoseEstimator::estimate(camera2Intrinsics, targetPoints, camera2ImagePoints);

	const CameraPose camera2ToCamera1(
		camera1TargetPose.cameraFromTarget * camera2TargetPose.cameraFromTarget.inverse());
	const CameraPose camera2ToWorld(camera1ToWorld.cameraToWorld() * camera2ToCamera1.cameraToWorld());
	const double combinedRms = std::sqrt((
		camera1TargetPose.reprojectionRmsPixels * camera1TargetPose.reprojectionRmsPixels +
		camera2TargetPose.reprojectionRmsPixels * camera2TargetPose.reprojectionRmsPixels) / 2.0);

	return {
		camera2ToCamera1,
		camera2ToWorld,
		camera1TargetPose.reprojectionRmsPixels,
		camera2TargetPose.reprojectionRmsPixels,
		combinedRms};
}
