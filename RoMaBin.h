#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"
#include "Point3D.h"

#include <Eigen/Core>

#include <QString>

#include <cstddef>
#include <vector>

namespace roma
{
	struct Match2D
	{
		Eigen::Vector2d pointA = Eigen::Vector2d::Zero();
		Eigen::Vector2d pointB = Eigen::Vector2d::Zero();
	};

	std::vector<Match2D> loadMatchesBin(const QString& path);
	std::vector<geometry::Point3D> triangulateMatches(
		const geometry::CameraCalibration& cameraA,
		const geometry::CameraCalibration& cameraB,
		const std::vector<Match2D>& matches,
		std::size_t* failedCount = nullptr);
	std::vector<geometry::Point3D> filterInsideCylinder(
		const std::vector<geometry::Point3D>& points,
		const geometry::BoundingCylinder& cylinder,
		std::size_t* rejectedCount = nullptr);
	void exportXyz(const QString& path, const std::vector<geometry::Point3D>& points);
}
