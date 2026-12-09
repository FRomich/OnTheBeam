#include "PlanarPoseEstimator.h"

#include <Eigen/LU>
#include <Eigen/SVD>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{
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
}

geometry::PlanarPoseEstimator::Result geometry::PlanarPoseEstimator::estimate(
	const CameraIntrinsics& intrinsics, const PlanarPoints& targetPoints, const ImagePoints& imagePoints)
{
	double scale = 0.0;
	for (std::size_t first = 0; first < targetPoints.size(); ++first)
	{
		if (!targetPoints[first].allFinite())
		{
			throw std::invalid_argument("Target points must have finite coordinates.");
		}
		if (!imagePoints[first].allFinite())
		{
			throw std::invalid_argument("Image points must have finite coordinates.");
		}
		for (std::size_t second = first + 1; second < targetPoints.size(); ++second)
		{
			scale = std::max(scale, (targetPoints[first] - targetPoints[second]).norm());
		}
	}
	if (!std::isfinite(scale) || scale <= 0.0)
	{
		throw std::invalid_argument("Target points must span a non-zero area.");
	}

	Eigen::Matrix<double, 8, 8> system;
	Eigen::Matrix<double, 8, 1> observations;
	for (Eigen::Index index = 0; index < 4; ++index)
	{
		const Eigen::Vector2d target = targetPoints[static_cast<std::size_t>(index)] / scale;
		const Eigen::Vector2d image = undistort(intrinsics, imagePoints[static_cast<std::size_t>(index)]);
		const double x = target.x();
		const double y = target.y();
		const double u = image.x();
		const double v = image.y();

		system.row(2 * index) << x, y, 1.0, 0.0, 0.0, 0.0, -u * x, -u * y;
		observations(2 * index) = u;
		system.row(2 * index + 1) << 0.0, 0.0, 0.0, x, y, 1.0, -v * x, -v * y;
		observations(2 * index + 1) = v;
	}

	const Eigen::FullPivLU<Eigen::Matrix<double, 8, 8>> decomposition(system);
	if (decomposition.rank() < 8)
	{
		throw std::invalid_argument("The four target points do not define a stable planar homography.");
	}
	const Eigen::Matrix<double, 8, 1> coefficients = decomposition.solve(observations);
	if (!coefficients.allFinite())
	{
		throw std::runtime_error("Failed to estimate the planar homography.");
	}
	Eigen::Matrix3d homography;
	homography << coefficients(0), coefficients(1), coefficients(2),
		coefficients(3), coefficients(4), coefficients(5),
		coefficients(6), coefficients(7), 1.0;

	const Eigen::Vector3d firstColumn = homography.col(0);
	const Eigen::Vector3d secondColumn = homography.col(1);
	const Eigen::Vector3d thirdColumn = homography.col(2);
	const double columnScale = firstColumn.norm() + secondColumn.norm();
	if (!std::isfinite(columnScale) || columnScale <= 1e-12)
	{
		throw std::runtime_error("The estimated homography has degenerate rotation columns.");
	}

	double factor = 2.0 / columnScale;
	if (factor * thirdColumn.z() < 0.0)
	{
		factor = -factor;
	}

	Eigen::Matrix3d approximateRotation;
	approximateRotation.col(0) = factor * firstColumn;
	approximateRotation.col(1) = factor * secondColumn;
	approximateRotation.col(2) = approximateRotation.col(0).cross(approximateRotation.col(1));
	Eigen::JacobiSVD<Eigen::Matrix3d> rotationSvd(approximateRotation, Eigen::ComputeFullU | Eigen::ComputeFullV);
	Eigen::Matrix3d rotation = rotationSvd.matrixU() * rotationSvd.matrixV().transpose();
	if (rotation.determinant() < 0.0)
	{
		Eigen::Matrix3d correctedU = rotationSvd.matrixU();
		correctedU.col(2) *= -1.0;
		rotation = correctedU * rotationSvd.matrixV().transpose();
	}

	Result result;
	result.cameraFromTarget.linear() = rotation;
	result.cameraFromTarget.translation() = factor * thirdColumn * scale;

	double squaredError = 0.0;
	for (std::size_t index = 0; index < targetPoints.size(); ++index)
	{
		const Eigen::Vector3d target(targetPoints[index].x(), targetPoints[index].y(), 0.0);
		const Eigen::Vector3d pointInCamera = result.cameraFromTarget * target;
		if (!pointInCamera.allFinite() || pointInCamera.z() <= 0.0)
		{
			throw std::runtime_error("The estimated target pose is behind the camera.");
		}
		const Eigen::Vector2d predicted = distort(intrinsics,
			Eigen::Vector2d(pointInCamera.x() / pointInCamera.z(), pointInCamera.y() / pointInCamera.z()));
		const Eigen::Vector2d error = predicted - imagePoints[index];
		squaredError += error.squaredNorm();
	}
	result.reprojectionRmsPixels = std::sqrt(squaredError / static_cast<double>(targetPoints.size()));
	return result;
}
