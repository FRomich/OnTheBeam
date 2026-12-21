#pragma once

#include <Eigen/Core>

#include <vector>

namespace roma
{
	struct Match2D
	{
		Eigen::Vector2d pointA = Eigen::Vector2d::Zero();
		Eigen::Vector2d pointB = Eigen::Vector2d::Zero();
	};
}

class RoMaMatcher
{
public:
	struct Options
	{
		int maxMatches = 100000;
		float minOverlap = 0.05f;
		int modelSize = 512;
	};

	static std::vector<roma::Match2D> extract(
		const std::vector<float>& warpAB,
		const std::vector<float>& overlapAB,
		int widthA,
		int heightA,
		int widthB,
		int heightB,
		const Options& options = {});
};
