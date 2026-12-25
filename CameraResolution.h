#pragma once

#include <Eigen/Core>

#include <stdexcept>

namespace geometry
{
	class CameraResolution
	{
	public:
		using PixelVector = Eigen::Vector2i;

		CameraResolution(int widthMax, int heightMax, int offsetX = 0, int offsetY = 0, int width = 0, int height = 0)
			: m_maxSize(widthMax, heightMax)
			, m_size(width, height)
			, m_offset(offsetX, offsetY)
		{
			if (width <= 0 || height <= 0)
			{
				throw std::invalid_argument("CameraResolution dimensions must be positive.");
			}
			if (offsetX < 0 || offsetY < 0)
			{
				throw std::invalid_argument("CameraResolution offsets must be non-negative.");
			}
		}

		int widthMax() const noexcept { return m_maxSize.x(); }
		int heightMax() const noexcept { return m_maxSize.y(); }
		int offsetX() const noexcept { return m_offset.x(); }
		int offsetY() const noexcept { return m_offset.y(); }
		int width() const noexcept { return m_size.x(); }
		int height() const noexcept { return m_size.y(); }

		const PixelVector& sizeMax() const noexcept { return m_maxSize; }
		const PixelVector& size() const noexcept { return m_size; }
		const PixelVector& offset() const noexcept { return m_offset; }

		bool operator==(const CameraResolution& other) const noexcept
		{
			return m_maxSize == other.m_maxSize &&
				m_size == other.m_size &&
				m_offset == other.m_offset;
		}

		bool operator!=(const CameraResolution& other) const noexcept
		{
			return !(*this == other);
		}

	private:
		PixelVector m_maxSize;
		PixelVector m_size;
		PixelVector m_offset;
	};
}
