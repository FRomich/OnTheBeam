#include "CameraProjection.h"

#include <cmath>
#include <stdexcept>

Eigen::Vector2d geometry::CameraProjection::distort(
	const CameraIntrinsics& intrinsics, const Eigen::Vector2d& point)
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

Eigen::Vector2d geometry::CameraProjection::undistort(
	const CameraIntrinsics& intrinsics, const Eigen::Vector2d& pixel)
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
		const double nextX = (distortedX - tangentX) / radial;
		const double nextY = (distortedY - tangentY) / radial;
		if (!std::isfinite(nextX) || !std::isfinite(nextY))
		{
			throw std::runtime_error("Camera distortion produced non-finite undistorted coordinates.");
		}
		const bool converged = std::abs(nextX - x) <= 1e-12 && std::abs(nextY - y) <= 1e-12;
		x = nextX;
		y = nextY;
		if (converged)
		{
			break;
		}
	}
	return {x, y};
}

geometry::Ray3D geometry::CameraProjection::worldRay(
	const CameraIntrinsics& intrinsics, const CameraPose& cameraToWorld, const Eigen::Vector2d& pixel)
{
	const Eigen::Vector2d normalized = undistort(intrinsics, pixel);
	const Eigen::Vector3d cameraDirection(normalized.x(), normalized.y(), 1.0);
	const CameraPose::Transform& cameraToWorldTransform = cameraToWorld.cameraToWorld();
	const Eigen::Vector3d origin = cameraToWorldTransform.translation();
	const Eigen::Matrix3d rotation = cameraToWorldTransform.linear();
	return Ray3D(Point3D(origin), rotation * cameraDirection);
}
