#pragma once

#include <Eigen/Core>

#include <stdexcept>

namespace geometry
{
	class Point2D
	{
	public:
		using Vector = Eigen::Vector2d;

		Point2D() = default;

		Point2D(double x, double y)
			: m_coordinates(x, y)
		{
			if (!m_coordinates.allFinite())
			{
				throw std::invalid_argument("Point2D coordinates must be finite.");
			}
		}

		explicit Point2D(const Vector& coordinates)
			: m_coordinates(coordinates)
		{
			if (!m_coordinates.allFinite())
			{
				throw std::invalid_argument("Point2D coordinates must be finite.");
			}
		}

		double x() const noexcept { return m_coordinates.x(); }
		double y() const noexcept { return m_coordinates.y(); }
		const Vector& eigen() const noexcept { return m_coordinates; }

		double distanceTo(const Point2D& other) const
		{
			return (m_coordinates - other.m_coordinates).norm();
		}

	private:
		Vector m_coordinates = Vector::Zero();
	};
}
