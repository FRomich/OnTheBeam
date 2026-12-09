#pragma once

#include "Point3D.h"

#include <Eigen/Core>

#include <cmath>
#include <stdexcept>

namespace geometry
{
	class Plane3D
	{
	public:
		using Vector = Eigen::Vector3d;

		Plane3D(const Vector& normal, double offset)
		{
			const double normalLength = normal.stableNorm();
			if (!normal.allFinite() || !std::isfinite(offset) || !std::isfinite(normalLength) || normalLength <= 0.0)
			{
				throw std::invalid_argument("Plane3D requires a finite, non-zero normal and finite offset.");
			}

			m_normal = normal / normalLength;
			m_offset = offset / normalLength;
			if (!std::isfinite(m_offset))
			{
				throw std::invalid_argument("Plane3D normalized offset must be finite.");
			}
		}

		Plane3D(const Point3D& point, const Vector& normal)
			: Plane3D(normal, -normal.dot(point.eigen()))
		{
		}

		const Vector& normal() const noexcept { return m_normal; }
		double offset() const noexcept { return m_offset; }

		double signedDistanceTo(const Point3D& point) const
		{
			return m_normal.dot(point.eigen()) + m_offset;
		}

		Point3D project(const Point3D& point) const
		{
			return Point3D(point.eigen() - signedDistanceTo(point) * m_normal);
		}

	private:
		Vector m_normal = Vector::UnitZ();
		double m_offset = 0.0;
	};
}
