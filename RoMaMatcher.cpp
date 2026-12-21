#include "RoMaMatcher.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace
{
	struct Candidate
	{
		roma::Match2D match;
		float overlap = 0.0f;
	};

	float normalizedCoord(int index, int size)
	{
		if (size <= 1)
		{
			return 0.0f;
		}

		const float start = -1.0f + 1.0f / static_cast<float>(size);
		const float end = 1.0f - 1.0f / static_cast<float>(size);
		return start + (end - start) * static_cast<float>(index) / static_cast<float>(size - 1);
	}

	double toPixel(float normalized, int size)
	{
		return (static_cast<double>(normalized) + 1.0) * 0.5 * static_cast<double>(size);
	}

	bool inFrame(float x, float y, float limit)
	{
		return std::fabs(x) <= limit && std::fabs(y) <= limit;
	}
}

std::vector<roma::Match2D> RoMaMatcher::extract(
	const std::vector<float>& warpAB,
	const std::vector<float>& overlapAB,
	int widthA,
	int heightA,
	int widthB,
	int heightB,
	const Options& options)
{
	std::vector<roma::Match2D> matches;

	const int size = options.modelSize;
	if (size <= 0 || widthA <= 0 || heightA <= 0 || widthB <= 0 || heightB <= 0)
	{
		return matches;
	}

	const size_t cellCount = static_cast<size_t>(size) * static_cast<size_t>(size);
	if (warpAB.size() != cellCount * 2 || overlapAB.size() != cellCount)
	{
		return matches;
	}

	const float frameLimit = 1.0f - 1.0f / static_cast<float>(size);
	std::vector<Candidate> candidates;
	candidates.reserve(cellCount);

	for (int y = 0; y < size; ++y)
	{
		const float yA = normalizedCoord(y, size);
		for (int x = 0; x < size; ++x)
		{
			const size_t cell = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
			const float overlap = overlapAB[cell];
			const float xA = normalizedCoord(x, size);
			const float xB = warpAB[cell * 2];
			const float yB = warpAB[cell * 2 + 1];

			if (!std::isfinite(overlap) || !std::isfinite(xB) || !std::isfinite(yB))
			{
				continue;
			}
			if (overlap < options.minOverlap)
			{
				continue;
			}
			if (!inFrame(xA, yA, frameLimit) || !inFrame(xB, yB, frameLimit))
			{
				continue;
			}

			Candidate candidate;
			candidate.overlap = overlap;
			candidate.match.pointA = Eigen::Vector2d(toPixel(xA, widthA), toPixel(yA, heightA));
			candidate.match.pointB = Eigen::Vector2d(toPixel(xB, widthB), toPixel(yB, heightB));
			candidates.push_back(candidate);
		}
	}

	const size_t keep = options.maxMatches > 0
		? std::min(candidates.size(), static_cast<size_t>(options.maxMatches))
		: candidates.size();

	if (keep < candidates.size())
	{
		std::partial_sort(
			candidates.begin(),
			candidates.begin() + static_cast<std::ptrdiff_t>(keep),
			candidates.end(),
			[](const Candidate& left, const Candidate& right)
			{
				return left.overlap > right.overlap;
			});
	}

	matches.reserve(keep);
	for (size_t i = 0; i < keep; ++i)
	{
		matches.push_back(candidates[i].match);
	}

	return matches;
}
