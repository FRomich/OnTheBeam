#pragma once

#include "Point3D.h"

#include <Eigen/Core>

#include <cmath>
#include <stdexcept>

namespace geometry
{
	class BoundingCylinder
	{
	public:
		using Vector = Eigen::Vector3d;

		BoundingCylinder() = default;

		BoundingCylinder(const Point3D& axisPoint, const Vector& axisDirection, double radius)
			: m_axisPoint(axisPoint)
			, m_radius(radius)
		{
			const double directionLength = axisDirection.norm();
			if (!axisDirection.allFinite() || !std::isfinite(directionLength) || directionLength <= 0.0)
			{
				throw std::invalid_argument("BoundingCylinder requires a finite, non-zero axis direction.");
			}
			if (!std::isfinite(radius) || radius <= 0.0)
			{
				throw std::invalid_argument("BoundingCylinder radius must be finite and positive.");
			}

			m_axisDirection = axisDirection / directionLength;
		}

		const Point3D& axisPoint() const noexcept { return m_axisPoint; }
		const Vector& axisDirection() const noexcept { return m_axisDirection; }
		double radius() const noexcept { return m_radius; }

		bool isValid() const noexcept
		{
			return m_radius > 0.0 && m_axisDirection.norm() > 0.0;
		}

		bool contains(const Point3D& point) const
		{
			if (!isValid())
			{
				return false;
			}

			const Vector offset = point.eigen() - m_axisPoint.eigen();
			const Vector radialOffset = offset - m_axisDirection * offset.dot(m_axisDirection);
			const double radialDistance = radialOffset.norm();
			return std::isfinite(radialDistance) && radialDistance <= m_radius;
		}

		bool operator==(const BoundingCylinder& other) const noexcept
		{
			return m_axisPoint.eigen() == other.m_axisPoint.eigen() &&
				m_axisDirection == other.m_axisDirection &&
				m_radius == other.m_radius;
		}

		bool operator!=(const BoundingCylinder& other) const noexcept
		{
			return !(*this == other);
		}

	private:
		Point3D m_axisPoint;
		Vector m_axisDirection = Vector::Zero();
		double m_radius = 0.0;
	};
}
