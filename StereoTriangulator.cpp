#include "StereoTriangulator.h"

#include "CameraProjection.h"

#include <cmath>
#include <stdexcept>

namespace
{
	bool undistortPixel(const geometry::CameraIntrinsics& intrinsics, const Eigen::Vector2d& pixel,
		Eigen::Vector2d& undistorted)
	{
		const double distortedX = (pixel.x() - intrinsics.cx()) / intrinsics.fx();
		const double distortedY = (pixel.y() - intrinsics.cy()) / intrinsics.fy();
		if (!std::isfinite(distortedX) || !std::isfinite(distortedY))
		{
			return false;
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
				return false;
			}

			const double tangentX = 2.0 * intrinsics.p1() * x * y +
				intrinsics.p2() * (radiusSquared + 2.0 * x * x);
			const double tangentY = intrinsics.p1() * (radiusSquared + 2.0 * y * y) +
				2.0 * intrinsics.p2() * x * y;
			const double nextX = (distortedX - tangentX) / radial;
			const double nextY = (distortedY - tangentY) / radial;
			if (!std::isfinite(nextX) || !std::isfinite(nextY))
			{
				return false;
			}
			const bool converged = std::abs(nextX - x) <= 1e-12 && std::abs(nextY - y) <= 1e-12;
			x = nextX;
			y = nextY;
			if (converged)
			{
				break;
			}
		}

		undistorted = {x, y};
		return true;
	}

	bool worldDirection(const geometry::CameraCalibration& camera, const Eigen::Vector2d& pixel,
		Eigen::Vector3d& origin, Eigen::Vector3d& direction)
	{
		const Eigen::Vector2d sensorPixel = pixel + camera.resolution().offset().cast<double>();
		Eigen::Vector2d undistorted;
		if (!undistortPixel(camera.intrinsics(), sensorPixel, undistorted))
		{
			return false;
		}

		const geometry::CameraPose::Transform& cameraToWorld = camera.pose().cameraToWorld();
		origin = cameraToWorld.translation();
		direction = cameraToWorld.linear() * Eigen::Vector3d(undistorted.x(), undistorted.y(), 1.0);
		const double directionLength = direction.norm();
		if (!origin.allFinite() || !direction.allFinite() ||
			!std::isfinite(directionLength) || directionLength <= 0.0)
		{
			return false;
		}

		direction /= directionLength;
		return true;
	}
}

bool geometry::StereoTriangulator::tryTriangulate(
	const CameraCalibration& firstCamera, const Eigen::Vector2d& firstPixel,
	const CameraCalibration& secondCamera, const Eigen::Vector2d& secondPixel, Point3D& point)
{
	Eigen::Vector3d firstOrigin;
	Eigen::Vector3d secondOrigin;
	Eigen::Vector3d firstDirection;
	Eigen::Vector3d secondDirection;
	if (!worldDirection(firstCamera, firstPixel, firstOrigin, firstDirection) ||
		!worldDirection(secondCamera, secondPixel, secondOrigin, secondDirection))
	{
		return false;
	}

	const Eigen::Vector3d originDelta = firstOrigin - secondOrigin;
	const double firstDot = firstDirection.dot(firstDirection);
	const double directionDot = firstDirection.dot(secondDirection);
	const double secondDot = secondDirection.dot(secondDirection);
	const double firstOriginDot = firstDirection.dot(originDelta);
	const double secondOriginDot = secondDirection.dot(originDelta);
	const double denominator = firstDot * secondDot - directionDot * directionDot;
	if (!std::isfinite(denominator) || std::abs(denominator) <= 1e-12)
	{
		return false;
	}

	const double firstDistance = (directionDot * secondOriginDot - secondDot * firstOriginDot) / denominator;
	const double secondDistance = (firstDot * secondOriginDot - directionDot * firstOriginDot) / denominator;
	if (!std::isfinite(firstDistance) || !std::isfinite(secondDistance) ||
		firstDistance <= 0.0 || secondDistance <= 0.0)
	{
		return false;
	}

	const Eigen::Vector3d firstPoint = firstOrigin + firstDistance * firstDirection;
	const Eigen::Vector3d secondPoint = secondOrigin + secondDistance * secondDirection;
	const Eigen::Vector3d midpoint = 0.5 * (firstPoint + secondPoint);
	if (!midpoint.allFinite())
	{
		return false;
	}

	point = Point3D(midpoint);
	return true;
}

geometry::Point3D geometry::StereoTriangulator::triangulate(
	const CameraCalibration& firstCamera, const Eigen::Vector2d& firstPixel,
	const CameraCalibration& secondCamera, const Eigen::Vector2d& secondPixel)
{
	Point3D point;
	if (!tryTriangulate(firstCamera, firstPixel, secondCamera, secondPixel, point))
	{
		throw std::runtime_error("The camera rays cannot be triangulated.");
	}
	return point;
}
