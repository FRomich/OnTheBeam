#include "StereoTriangulator.h"

#include "CameraProjection.h"
#include "Ray3D.h"

#include <cmath>
#include <stdexcept>

geometry::Point3D geometry::StereoTriangulator::triangulate(
	const CameraCalibration& firstCamera, const Eigen::Vector2d& firstPixel,
	const CameraCalibration& secondCamera, const Eigen::Vector2d& secondPixel)
{
	const Eigen::Vector2d firstSensorPixel = firstPixel +
		firstCamera.resolution().offset().cast<double>();
	const Eigen::Vector2d secondSensorPixel = secondPixel +
		secondCamera.resolution().offset().cast<double>();
	const Ray3D firstRay = CameraProjection::worldRay(
		firstCamera.intrinsics(), firstCamera.pose(), firstSensorPixel);
	const Ray3D secondRay = CameraProjection::worldRay(
		secondCamera.intrinsics(), secondCamera.pose(), secondSensorPixel);

	const Eigen::Vector3d firstOrigin = firstRay.origin().eigen();
	const Eigen::Vector3d secondOrigin = secondRay.origin().eigen();
	const Eigen::Vector3d firstDirection = firstRay.direction();
	const Eigen::Vector3d secondDirection = secondRay.direction();
	const Eigen::Vector3d originDelta = firstOrigin - secondOrigin;

	const double firstDot = firstDirection.dot(firstDirection);
	const double directionDot = firstDirection.dot(secondDirection);
	const double secondDot = secondDirection.dot(secondDirection);
	const double firstOriginDot = firstDirection.dot(originDelta);
	const double secondOriginDot = secondDirection.dot(originDelta);
	const double denominator = firstDot * secondDot - directionDot * directionDot;
	if (!std::isfinite(denominator) || std::abs(denominator) <= 1e-12)
	{
		throw std::runtime_error("The camera rays are parallel and cannot be triangulated.");
	}

	const double firstDistance = (directionDot * secondOriginDot - secondDot * firstOriginDot) / denominator;
	const double secondDistance = (firstDot * secondOriginDot - directionDot * firstOriginDot) / denominator;
	if (!std::isfinite(firstDistance) || !std::isfinite(secondDistance) ||
		firstDistance <= 0.0 || secondDistance <= 0.0)
	{
		throw std::runtime_error("The triangulated point lies behind a camera.");
	}

	const Eigen::Vector3d firstPoint = firstOrigin + firstDistance * firstDirection;
	const Eigen::Vector3d secondPoint = secondOrigin + secondDistance * secondDirection;
	return Point3D(0.5 * (firstPoint + secondPoint));
}
