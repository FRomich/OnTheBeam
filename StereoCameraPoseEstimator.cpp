#include "StereoCameraPoseEstimator.h"

#include <Eigen/Cholesky>
#include <Eigen/Eigenvalues>
#include <Eigen/Geometry>
#include <Eigen/SVD>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
	using TargetPoints = std::array<Eigen::Vector3d, 4>;
	using ImagePoints = geometry::PlanarPoseEstimator::ImagePoints;
	using PoseResult = geometry::PlanarPoseEstimator::Result;
	using PoseTransform = Eigen::Isometry3d;
	using PoseIncrement = Eigen::Matrix<double, 6, 1>;
	using ReprojectionResidual = Eigen::Matrix<double, 8, 1>;

	TargetPoints buildTargetPoints(const geometry::StereoCameraPoseEstimator::Distances& distances)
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
			throw std::invalid_argument("The six distances do not define a valid 3D target geometry.");
		}

		Eigen::Matrix<double, 4, 3> coordinates;
		for (Eigen::Index axis = 0; axis < 3; ++axis)
		{
			const Eigen::Index eigenIndex = 3 - axis;
			coordinates.col(axis) = solver.eigenvectors().col(eigenIndex) *
				std::sqrt(std::max(0.0, eigenvalues(eigenIndex)));
		}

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
			throw std::invalid_argument("The six distances are inconsistent with a 3D target.");
		}

		TargetPoints targetPoints;
		for (std::size_t index = 0; index < targetPoints.size(); ++index)
		{
			targetPoints[index] = coordinates.row(static_cast<Eigen::Index>(index)).transpose();
		}
		return targetPoints;
	}

	Eigen::Vector2d distort(const geometry::CameraIntrinsics& intrinsics, const Eigen::Vector2d& point)
	{
		const double x = point.x();
		const double y = point.y();
		const double radiusSquared = x * x + y * y;
		const double radial = 1.0 + intrinsics.k1() * radiusSquared +
			intrinsics.k2() * radiusSquared * radiusSquared +
			intrinsics.k3() * radiusSquared * radiusSquared * radiusSquared;
		const double distortedX = x * radial + 2.0 * intrinsics.p1() * x * y +
			intrinsics.p2() * (radiusSquared + 2.0 * x * x);
		const double distortedY = y * radial + intrinsics.p1() * (radiusSquared + 2.0 * y * y) +
			2.0 * intrinsics.p2() * x * y;
		return {intrinsics.fx() * distortedX + intrinsics.cx(),
			intrinsics.fy() * distortedY + intrinsics.cy()};
	}

	bool projectPoints(const geometry::CameraIntrinsics& intrinsics,
		const TargetPoints& targetPoints, const ImagePoints& imagePoints,
		const PoseTransform& cameraFromTarget, ReprojectionResidual& residual)
	{
		for (std::size_t index = 0; index < targetPoints.size(); ++index)
		{
			const Eigen::Vector3d pointInCamera = cameraFromTarget * targetPoints[index];
			if (!pointInCamera.allFinite() || pointInCamera.z() <= 1e-8)
			{
				return false;
			}
			const Eigen::Vector2d predicted = distort(intrinsics,
				Eigen::Vector2d(pointInCamera.x() / pointInCamera.z(), pointInCamera.y() / pointInCamera.z()));
			if (!predicted.allFinite())
			{
				return false;
			}
			residual.segment<2>(static_cast<Eigen::Index>(index * 2)) = predicted - imagePoints[index];
		}
		return residual.allFinite();
	}

	PoseTransform applyIncrement(const PoseTransform& pose, const PoseIncrement& increment)
	{
		PoseTransform updated = PoseTransform::Identity();
		const Eigen::Vector3d rotation = increment.head<3>();
		const double angle = rotation.norm();
		updated.linear() = (angle > 0.0
			? Eigen::AngleAxisd(angle, rotation / angle).toRotationMatrix()
			: Eigen::Matrix3d::Identity()) * pose.linear();
		updated.translation() = pose.translation() + increment.tail<3>();
		return updated;
	}

	PoseResult refinePose(const geometry::CameraIntrinsics& intrinsics,
		const TargetPoints& targetPoints, const ImagePoints& imagePoints,
		const PoseTransform& initialPose, double targetScale)
	{
		PoseTransform pose = initialPose;
		ReprojectionResidual residual;
		if (!projectPoints(intrinsics, targetPoints, imagePoints, pose, residual))
		{
			throw std::runtime_error("The initial camera pose places target points behind the camera.");
		}

		double cost = residual.squaredNorm();
		double damping = 1e-3;
		const double rotationStep = 1e-6;
		const double translationStep = std::max(1e-5, targetScale * 1e-6);
		for (int iteration = 0; iteration < 100; ++iteration)
		{
			Eigen::Matrix<double, 8, 6> jacobian;
			for (Eigen::Index column = 0; column < 6; ++column)
			{
				const double step = column < 3 ? rotationStep : translationStep;
				PoseIncrement increment = PoseIncrement::Zero();
				increment(column) = step;
				ReprojectionResidual perturbedResidual;
				if (projectPoints(intrinsics, targetPoints, imagePoints,
					applyIncrement(pose, increment), perturbedResidual))
				{
					jacobian.col(column) = (perturbedResidual - residual) / step;
				}
				else
				{
					increment(column) = -step;
					if (!projectPoints(intrinsics, targetPoints, imagePoints,
						applyIncrement(pose, increment), perturbedResidual))
					{
						throw std::runtime_error("Could not linearize the camera pose near the current estimate.");
					}
					jacobian.col(column) = (residual - perturbedResidual) / step;
				}
			}

			const Eigen::Matrix<double, 6, 6> normal = jacobian.transpose() * jacobian;
			const Eigen::Matrix<double, 6, 1> gradient = jacobian.transpose() * residual;
			Eigen::Matrix<double, 6, 6> dampedNormal = normal;
			dampedNormal.diagonal().array() += damping * normal.diagonal().cwiseMax(1.0).array();
			const PoseIncrement increment = -dampedNormal.ldlt().solve(gradient);
			if (!increment.allFinite())
			{
				throw std::runtime_error("Camera pose refinement failed to converge.");
			}
			if (increment.norm() < 1e-9)
			{
				break;
			}

			const PoseTransform candidate = applyIncrement(pose, increment);
			ReprojectionResidual candidateResidual;
			if (projectPoints(intrinsics, targetPoints, imagePoints, candidate, candidateResidual) &&
				candidateResidual.squaredNorm() < cost)
			{
				pose = candidate;
				residual = candidateResidual;
				cost = residual.squaredNorm();
				damping = std::max(1e-12, damping * 0.3);
			}
			else
			{
				damping *= 10.0;
				if (damping > 1e12)
				{
					break;
				}
			}
		}

		PoseResult result;
		result.cameraFromTarget = pose;
		result.reprojectionRmsPixels = std::sqrt(cost / static_cast<double>(targetPoints.size()));
		return result;
	}

	Eigen::Vector2d undistort(const geometry::CameraIntrinsics& intrinsics, const Eigen::Vector2d& pixel)
	{
		const double distortedX = (pixel.x() - intrinsics.cx()) / intrinsics.fx();
		const double distortedY = (pixel.y() - intrinsics.cy()) / intrinsics.fy();
		if (!std::isfinite(distortedX) || !std::isfinite(distortedY))
		{
			throw std::invalid_argument("Image points must have finite coordinates.");
		}

		double x = distortedX;
		double y = distortedY;
		for (int iteration = 0; iteration < 20; ++iteration)
		{
			const double radiusSquared = x * x + y * y;
			const double radial = 1.0 + intrinsics.k1() * radiusSquared +
				intrinsics.k2() * radiusSquared * radiusSquared +
				intrinsics.k3() * radiusSquared * radiusSquared * radiusSquared;
			if (!std::isfinite(radial) || std::abs(radial) < 1e-12)
			{
				throw std::runtime_error("Camera distortion cannot be inverted for an image point.");
			}
			const double tangentX = 2.0 * intrinsics.p1() * x * y +
				intrinsics.p2() * (radiusSquared + 2.0 * x * x);
			const double tangentY = intrinsics.p1() * (radiusSquared + 2.0 * y * y) +
				2.0 * intrinsics.p2() * x * y;
			x = (distortedX - tangentX) / radial;
			y = (distortedY - tangentY) / radial;
			if (!std::isfinite(x) || !std::isfinite(y))
			{
				throw std::runtime_error("Camera distortion produced non-finite undistorted coordinates.");
			}
		}
		return {x, y};
	}

	using DepthResidual = Eigen::Matrix<double, 6, 1>;
	using DepthJacobian = Eigen::Matrix<double, 6, 4>;
	using DepthIncrement = Eigen::Matrix<double, 4, 1>;
	using PointPair = std::array<std::size_t, 2>;
	constexpr std::array<PointPair, 6> pointPairs{{
		{{0, 1}}, {{0, 2}}, {{0, 3}}, {{1, 2}}, {{1, 3}}, {{2, 3}}}};

	bool depthResiduals(const std::array<Eigen::Vector3d, 4>& rays,
		const std::array<double, 6>& distances, const DepthIncrement& logDepths,
		DepthResidual& residual, DepthJacobian* jacobian = nullptr)
	{
		const Eigen::Vector4d depths = logDepths.array().exp();
		if (!depths.allFinite() || (depths.array() <= 1e-8).any())
		{
			return false;
		}
		for (std::size_t pairIndex = 0; pairIndex < pointPairs.size(); ++pairIndex)
		{
			const auto [first, second] = pointPairs[pairIndex];
			const double firstDepth = depths(static_cast<Eigen::Index>(first));
			const double secondDepth = depths(static_cast<Eigen::Index>(second));
			const double rayDot = rays[first].dot(rays[second]);
			const double squaredDistance = firstDepth * firstDepth * rays[first].squaredNorm() +
				secondDepth * secondDepth * rays[second].squaredNorm() -
				2.0 * firstDepth * secondDepth * rayDot;
			if (!std::isfinite(squaredDistance) || squaredDistance <= 1e-16)
			{
				return false;
			}
			const double reconstructedDistance = std::sqrt(squaredDistance);
			residual(static_cast<Eigen::Index>(pairIndex)) = reconstructedDistance - distances[pairIndex];
			if (jacobian != nullptr)
			{
				(*jacobian)(static_cast<Eigen::Index>(pairIndex), static_cast<Eigen::Index>(first)) =
					(firstDepth * firstDepth * rays[first].squaredNorm() - firstDepth * secondDepth * rayDot) /
					reconstructedDistance;
				(*jacobian)(static_cast<Eigen::Index>(pairIndex), static_cast<Eigen::Index>(second)) =
					(secondDepth * secondDepth * rays[second].squaredNorm() - firstDepth * secondDepth * rayDot) /
					reconstructedDistance;
			}
		}
		return residual.allFinite();
	}

	std::vector<Eigen::Vector4d> estimatePointDepths(
		const std::array<Eigen::Vector3d, 4>& rays, const std::array<double, 6>& distances)
	{
		double maximumDistance = 0.0;
		double maximumRaySeparation = 0.0;
		for (std::size_t index = 0; index < distances.size(); ++index)
		{
			maximumDistance = std::max(maximumDistance, distances[index]);
			const auto [first, second] = pointPairs[index];
			maximumRaySeparation = std::max(maximumRaySeparation, (rays[first] - rays[second]).norm());
		}
		if (!std::isfinite(maximumRaySeparation) || maximumRaySeparation <= 1e-10)
		{
			throw std::invalid_argument("Image points do not provide enough angular separation to estimate pose.");
		}

		const double initialDepth = maximumDistance / maximumRaySeparation;
		const std::array<double, 3> seedScales{0.5, 1.0, 2.0};
		const double distanceTolerance = std::max(1.0, maximumDistance * 0.02);//max error %
		std::vector<Eigen::Vector4d> solutions;
		for (const double redScale : seedScales)
		{
			for (const double greenScale : seedScales)
			{
				for (const double blueScale : seedScales)
				{
					for (const double orangeScale : seedScales)
					{
						DepthIncrement logDepths;
						logDepths << std::log(initialDepth * redScale),
							std::log(initialDepth * greenScale),
							std::log(initialDepth * blueScale),
							std::log(initialDepth * orangeScale);
						DepthResidual residual;
						if (!depthResiduals(rays, distances, logDepths, residual))
						{
							continue;
						}
						double cost = residual.squaredNorm();
						double damping = 1e-3;
						for (int iteration = 0; iteration < 100; ++iteration)
						{
							DepthJacobian jacobian = DepthJacobian::Zero();
							if (!depthResiduals(rays, distances, logDepths, residual, &jacobian))
							{
								break;
							}
							const Eigen::Matrix4d normal = jacobian.transpose() * jacobian;
							const DepthIncrement gradient = jacobian.transpose() * residual;
							Eigen::Matrix4d dampedNormal = normal;
							dampedNormal.diagonal().array() += damping * normal.diagonal().cwiseMax(1e-12).array();
							const DepthIncrement increment = -dampedNormal.ldlt().solve(gradient);
							if (!increment.allFinite() || increment.norm() < 1e-10)
							{
								break;
							}

							const DepthIncrement candidateDepths = logDepths + increment;
							DepthResidual candidateResidual;
							if (depthResiduals(rays, distances, candidateDepths, candidateResidual) &&
								candidateResidual.squaredNorm() < cost)
							{
								logDepths = candidateDepths;
								residual = candidateResidual;
								cost = residual.squaredNorm();
								damping = std::max(1e-12, damping * 0.3);
							}
							else
							{
								damping *= 10.0;
								if (damping > 1e12)
								{
									break;
								}
							}
						}

						if (residual.cwiseAbs().maxCoeff() <= distanceTolerance)
						{
							const Eigen::Vector4d depths = logDepths.array().exp();
							if (std::none_of(solutions.begin(), solutions.end(), [&depths](const Eigen::Vector4d& existing)
								{ return (existing - depths).norm() < 1e-4; }))
							{
								solutions.push_back(depths);
							}
						}
					}
				}
			}
		}
		if (solutions.empty())
		{
			throw std::runtime_error("Could not solve 3D point depths from the six target distances and image rays.");
		}
		return solutions;
	}

	PoseTransform alignTargetToCamera(const TargetPoints& targetPoints,
		const std::array<Eigen::Vector3d, 4>& cameraPoints)
	{
		Eigen::Vector3d targetCentroid = Eigen::Vector3d::Zero();
		Eigen::Vector3d cameraCentroid = Eigen::Vector3d::Zero();
		for (std::size_t index = 0; index < targetPoints.size(); ++index)
		{
			targetCentroid += targetPoints[index];
			cameraCentroid += cameraPoints[index];
		}
		targetCentroid /= static_cast<double>(targetPoints.size());
		cameraCentroid /= static_cast<double>(cameraPoints.size());

		Eigen::Matrix3d covariance = Eigen::Matrix3d::Zero();
		for (std::size_t index = 0; index < targetPoints.size(); ++index)
		{
			covariance.noalias() += (targetPoints[index] - targetCentroid) *
				(cameraPoints[index] - cameraCentroid).transpose();
		}
		const Eigen::JacobiSVD<Eigen::Matrix3d> svd(covariance, Eigen::ComputeFullU | Eigen::ComputeFullV);
		Eigen::Matrix3d correction = Eigen::Matrix3d::Identity();
		correction(2, 2) = (svd.matrixV() * svd.matrixU().transpose()).determinant();
		PoseTransform pose = PoseTransform::Identity();
		pose.linear() = svd.matrixV() * correction * svd.matrixU().transpose();
		pose.translation() = cameraCentroid - pose.linear() * targetCentroid;
		return pose;
	}

	PoseResult estimateCameraPose(const geometry::CameraIntrinsics& intrinsics,
		const TargetPoints& targetPoints, const ImagePoints& imagePoints,
		const std::array<double, 6>& distances)
	{
		std::array<Eigen::Vector3d, 4> rays;
		for (std::size_t index = 0; index < rays.size(); ++index)
		{
			const Eigen::Vector2d normalized = undistort(intrinsics, imagePoints[index]);
			rays[index] = Eigen::Vector3d(normalized.x(), normalized.y(), 1.0);
		}

		const std::vector<Eigen::Vector4d> depthSolutions = estimatePointDepths(rays, distances);
		PoseResult bestResult;
		bestResult.reprojectionRmsPixels = std::numeric_limits<double>::infinity();
		std::string lastError;
		for (const Eigen::Vector4d& depths : depthSolutions)
		{
			std::array<Eigen::Vector3d, 4> cameraPoints;
			for (std::size_t index = 0; index < cameraPoints.size(); ++index)
			{
				cameraPoints[index] = depths(static_cast<Eigen::Index>(index)) * rays[index];
			}
			try
			{
				const PoseTransform initialPose = alignTargetToCamera(targetPoints, cameraPoints);
				const PoseResult candidate = refinePose(intrinsics, targetPoints, imagePoints, initialPose,
					*std::max_element(distances.begin(), distances.end()));
				if (candidate.reprojectionRmsPixels < bestResult.reprojectionRmsPixels)
				{
					bestResult = candidate;
				}
			}
			catch (const std::exception& exception)
			{
				lastError = exception.what();
			}
		}

		if (!std::isfinite(bestResult.reprojectionRmsPixels))
		{
			throw std::runtime_error("Could not estimate a valid camera pose from the four 3D points. " + lastError);
		}
		return bestResult;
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
	const TargetPoints targetPoints = buildTargetPoints(targetDistances);
	const std::array<double, 6> distances{
		targetDistances.redGreen,
		targetDistances.redBlue,
		targetDistances.redOrange,
		targetDistances.greenBlue,
		targetDistances.greenOrange,
		targetDistances.blueOrange};
	TargetPoints mirroredTargetPoints = targetPoints;
	for (Eigen::Vector3d& point : mirroredTargetPoints)
	{
		point.z() *= -1.0;
	}

	PoseResult bestCamera1TargetPose;
	PoseResult bestCamera2TargetPose;
	double bestCombinedRms = std::numeric_limits<double>::infinity();
	std::string lastError;
	const std::array<const TargetPoints*, 2> candidateTargets{&targetPoints, &mirroredTargetPoints};
	for (const TargetPoints* candidateTarget : candidateTargets)
	{
		try
		{
			const PoseResult camera1TargetPose =
				estimateCameraPose(camera1Intrinsics, *candidateTarget, camera1ImagePoints, distances);
			const PoseResult camera2TargetPose =
				estimateCameraPose(camera2Intrinsics, *candidateTarget, camera2ImagePoints, distances);
			const double combinedRms = std::sqrt((
				camera1TargetPose.reprojectionRmsPixels * camera1TargetPose.reprojectionRmsPixels +
				camera2TargetPose.reprojectionRmsPixels * camera2TargetPose.reprojectionRmsPixels) / 2.0);
			if (combinedRms < bestCombinedRms)
			{
				bestCamera1TargetPose = camera1TargetPose;
				bestCamera2TargetPose = camera2TargetPose;
				bestCombinedRms = combinedRms;
			}
		}
		catch (const std::exception& exception)
		{
			lastError = exception.what();
		}
	}
	if (!std::isfinite(bestCombinedRms))
	{
		throw std::runtime_error("Could not estimate stereo camera poses. " + lastError);
	}

	const CameraPose camera2ToCamera1(
		bestCamera1TargetPose.cameraFromTarget * bestCamera2TargetPose.cameraFromTarget.inverse());
	const CameraPose camera2ToWorld(camera1ToWorld.cameraToWorld() * camera2ToCamera1.cameraToWorld());

	return {
		camera2ToCamera1,
		camera2ToWorld,
		bestCamera1TargetPose.reprojectionRmsPixels,
		bestCamera2TargetPose.reprojectionRmsPixels,
		bestCombinedRms};
}
