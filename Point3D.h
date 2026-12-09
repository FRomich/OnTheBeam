#pragma once

#include <Eigen/Core>

#include <stdexcept>

namespace geometry
{
	class Point3D
	{
	public:
		using Vector = Eigen::Vector3d;

		Point3D() = default;

		Point3D(double x, double y, double z)
			: m_coordinates(x, y, z)
		{
			if (!m_coordinates.allFinite())
			{
				throw std::invalid_argument("Point3D coordinates must be finite.");
			}
		}

		explicit Point3D(const Vector& coordinates)
			: m_coordinates(coordinates)
		{
			if (!m_coordinates.allFinite())
			{
				throw std::invalid_argument("Point3D coordinates must be finite.");
			}
		}

		double x() const noexcept { return m_coordinates.x(); }
		double y() const noexcept { return m_coordinates.y(); }
		double z() const noexcept { return m_coordinates.z(); }
		const Vector& eigen() const noexcept { return m_coordinates; }

		double distanceTo(const Point3D& other) const
		{
			return (m_coordinates - other.m_coordinates).norm();
		}

	private:
		Vector m_coordinates = Vector::Zero();
	};
}
