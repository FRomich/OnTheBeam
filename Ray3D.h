#pragma once

#include "Point3D.h"

#include <Eigen/Core>

#include <cmath>
#include <stdexcept>

namespace geometry
{
	class Ray3D
	{
	public:
		using Vector = Eigen::Vector3d;

		Ray3D(const Point3D& origin, const Vector& direction)
			: m_origin(origin)
		{
			const double directionLength = direction.norm();
			if (!direction.allFinite() || !std::isfinite(directionLength) || directionLength <= 0.0)
			{
				throw std::invalid_argument("Ray3D requires a finite, non-zero direction.");
			}

			m_direction = direction / directionLength;
		}

		const Point3D& origin() const noexcept { return m_origin; }
		const Vector& direction() const noexcept { return m_direction; }

		Point3D pointAt(double distance) const
		{
			if (!std::isfinite(distance) || distance < 0.0)
			{
				throw std::invalid_argument("Ray3D distance must be finite and non-negative.");
			}

			return Point3D(m_origin.eigen() + distance * m_direction);
		}

	private:
		Point3D m_origin;
		Vector m_direction = Vector::UnitZ();
	};
}
