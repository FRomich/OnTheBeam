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

		BoundingCylinder(const Point3D& axisPoint, const Vector& axisDirection, double radius, double length)
			: m_axisPoint(axisPoint)
			, m_radius(radius)
			, m_length(length)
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
			if (!std::isfinite(length) || length <= 0.0)
			{
				throw std::invalid_argument("BoundingCylinder length must be finite and positive.");
			}

			m_axisDirection = axisDirection / directionLength;
		}

		const Point3D& axisPoint() const noexcept { return m_axisPoint; }
		const Vector& axisDirection() const noexcept { return m_axisDirection; }
		double radius() const noexcept { return m_radius; }
		double length() const noexcept { return m_length; }

		bool isValid() const noexcept
		{
			return m_radius > 0.0 && m_length > 0.0 && m_axisDirection.norm() > 0.0;
		}

		bool contains(const Point3D& point) const
		{
			if (!isValid())
			{
				return false;
			}

			const Vector offset = point.eigen() - m_axisPoint.eigen();
			const double axialOffset = offset.dot(m_axisDirection);
			const double halfLength = m_length * 0.5;
			if (!std::isfinite(axialOffset) || axialOffset < -halfLength || axialOffset > halfLength)
			{
				return false;
			}

			const Vector radialOffset = offset - m_axisDirection * axialOffset;
			const double radialDistance = radialOffset.norm();
			return std::isfinite(radialDistance) && radialDistance <= m_radius;
		}

		bool operator==(const BoundingCylinder& other) const noexcept
		{
			return m_axisPoint.eigen() == other.m_axisPoint.eigen() &&
				m_axisDirection == other.m_axisDirection &&
				m_radius == other.m_radius &&
				m_length == other.m_length;
		}

		bool operator!=(const BoundingCylinder& other) const noexcept
		{
			return !(*this == other);
		}

	private:
		Point3D m_axisPoint;
		Vector m_axisDirection = Vector::Zero();
		double m_radius = 0.0;
		double m_length = 0.0;
	};
}
