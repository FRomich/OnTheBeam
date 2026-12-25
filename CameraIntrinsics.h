#pragma once

#include <Eigen/Core>

#include <cmath>
#include <stdexcept>
#include <utility>

class QString;
class QXmlStreamReader;
class QXmlStreamWriter;

namespace geometry
{
	class CameraIntrinsics
	{
	public:
		using RadialDistortion = Eigen::Vector3d;
		using TangentialDistortion = Eigen::Vector2d;
		using Matrix = Eigen::Matrix3d;

		CameraIntrinsics() = default;

		CameraIntrinsics(double fx, double fy, double cx, double cy,
			RadialDistortion radialDistortion = RadialDistortion::Zero(),
			TangentialDistortion tangentialDistortion = TangentialDistortion::Zero())
			: m_fx(fx)
			, m_fy(fy)
			, m_cx(cx)
			, m_cy(cy)
			, m_radialDistortion(std::move(radialDistortion))
			, m_tangentialDistortion(std::move(tangentialDistortion))
		{
			if (!std::isfinite(m_fx) || !std::isfinite(m_fy) || m_fx <= 0.0 || m_fy <= 0.0 ||
				!std::isfinite(m_cx) || !std::isfinite(m_cy) ||
				!m_radialDistortion.allFinite() || !m_tangentialDistortion.allFinite())
			{
				throw std::invalid_argument("CameraIntrinsics requires finite parameters and positive focal lengths.");
			}
		}

		double fx() const noexcept { return m_fx; }
		double fy() const noexcept { return m_fy; }
		double cx() const noexcept { return m_cx; }
		double cy() const noexcept { return m_cy; }
		double k1() const noexcept { return m_radialDistortion.x(); }
		double k2() const noexcept { return m_radialDistortion.y(); }
		double k3() const noexcept { return m_radialDistortion.z(); }
		double p1() const noexcept { return m_tangentialDistortion.x(); }
		double p2() const noexcept { return m_tangentialDistortion.y(); }

		const RadialDistortion& radialDistortion() const noexcept { return m_radialDistortion; }
		const TangentialDistortion& tangentialDistortion() const noexcept { return m_tangentialDistortion; }

		void saveXml(const QString& fileName) const;
		void writeXml(QXmlStreamWriter& writer) const;
		static CameraIntrinsics loadXml(const QString& fileName);
		static CameraIntrinsics readXml(QXmlStreamReader& reader);

		Matrix matrix() const noexcept
		{
			Matrix result = Matrix::Identity();
			result(0, 0) = m_fx;
			result(1, 1) = m_fy;
			result(0, 2) = m_cx;
			result(1, 2) = m_cy;
			return result;
		}

		bool operator==(const CameraIntrinsics& other) const noexcept
		{
			return m_fx == other.m_fx && m_fy == other.m_fy &&
				m_cx == other.m_cx && m_cy == other.m_cy &&
				m_radialDistortion == other.m_radialDistortion &&
				m_tangentialDistortion == other.m_tangentialDistortion;
		}

		bool operator!=(const CameraIntrinsics& other) const noexcept
		{
			return !(*this == other);
		}

	private:
		double m_fx = 1.0;
		double m_fy = 1.0;
		double m_cx = 0.0;
		double m_cy = 0.0;
		RadialDistortion m_radialDistortion = RadialDistortion::Zero();
		TangentialDistortion m_tangentialDistortion = TangentialDistortion::Zero();
	};
}
