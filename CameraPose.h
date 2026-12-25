#pragma once

#include "Point3D.h"

#include <Eigen/Geometry>

#include <cmath>
#include <stdexcept>

namespace geometry
{
	class CameraPose
	{
	public:
		using Transform = Eigen::Isometry3d;
		using Rotation = Eigen::Matrix3d;
		using Translation = Eigen::Vector3d;

		CameraPose() = default;

		CameraPose(const Rotation& rotation, const Translation& translation)
		{
			Transform transform = Transform::Identity();
			transform.linear() = rotation;
			transform.translation() = translation;
			setTransform(transform);
		}

		explicit CameraPose(const Transform& cameraToWorld)
		{
			setTransform(cameraToWorld);
		}

		const Transform& cameraToWorld() const noexcept { return m_cameraToWorld; }
		const Rotation& rotation() const noexcept { return m_cameraToWorld.linear(); }
		const Translation& translation() const noexcept { return m_cameraToWorld.translation(); }

		Point3D toWorld(const Point3D& pointInCamera) const
		{
			return Point3D(m_cameraToWorld * pointInCamera.eigen());
		}

		Point3D toCamera(const Point3D& pointInWorld) const
		{
			return Point3D(m_cameraToWorld.inverse() * pointInWorld.eigen());
		}

		CameraPose composedWith(const CameraPose& poseInThisCameraFrame) const
		{
			return CameraPose(m_cameraToWorld * poseInThisCameraFrame.m_cameraToWorld);
		}

		bool operator==(const CameraPose& other) const noexcept
		{
			return m_cameraToWorld.matrix() == other.m_cameraToWorld.matrix();
		}

		bool operator!=(const CameraPose& other) const noexcept
		{
			return !(*this == other);
		}

	private:
		void setTransform(const Transform& transform)
		{
			if (!transform.matrix().allFinite())
			{
				throw std::invalid_argument("CameraPose transform must be finite.");
			}

			const Rotation& rotation = transform.linear();
			constexpr double tolerance = 1e-8;
			if (!transform.matrix().row(3).isApprox(Eigen::RowVector4d(0.0, 0.0, 0.0, 1.0), tolerance) ||
				!(rotation.transpose() * rotation).isApprox(Rotation::Identity(), tolerance) ||
				std::abs(rotation.determinant() - 1.0) > tolerance)
			{
				throw std::invalid_argument("CameraPose rotation must be a proper orthonormal rotation.");
			}

			m_cameraToWorld = transform;
		}

		Transform m_cameraToWorld = Transform::Identity();
	};
}
