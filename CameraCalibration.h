#pragma once

#include "CameraIntrinsics.h"
#include "CameraPose.h"
#include "CameraResolution.h"

#include <chrono>
#include <stdexcept>
#include <string>
#include <utility>

namespace geometry
{
	class CameraCalibration
	{
	public:
		using Date = std::chrono::sys_days;

		CameraCalibration(std::string name, CameraIntrinsics intrinsics, CameraPose pose,
			CameraResolution resolution, Date calibrationDate = currentDate())
			: m_name(std::move(name))
			, m_calibrationDate(calibrationDate)
			, m_intrinsics(std::move(intrinsics))
			, m_pose(std::move(pose))
			, m_resolution(std::move(resolution))
		{
			if (m_name.empty())
			{
				throw std::invalid_argument("CameraCalibration name must not be empty.");
			}
		}

		static Date currentDate()
		{
			return std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now());
		}

		const std::string& name() const noexcept { return m_name; }
		Date calibrationDate() const noexcept { return m_calibrationDate; }
		const CameraIntrinsics& intrinsics() const noexcept { return m_intrinsics; }
		const CameraPose& pose() const noexcept { return m_pose; }
		const CameraResolution& resolution() const noexcept { return m_resolution; }

		void setName(std::string name)
		{
			if (name.empty())
			{
				throw std::invalid_argument("CameraCalibration name must not be empty.");
			}
			m_name = std::move(name);
		}

		void setCalibrationDate(Date date) noexcept { m_calibrationDate = date; }
		void setIntrinsics(CameraIntrinsics intrinsics) { m_intrinsics = std::move(intrinsics); }
		void setPose(CameraPose pose) { m_pose = std::move(pose); }
		void setResolution(CameraResolution resolution) { m_resolution = std::move(resolution); }

	private:
		std::string m_name;
		Date m_calibrationDate;
		CameraIntrinsics m_intrinsics;
		CameraPose m_pose;
		CameraResolution m_resolution;
	};
}
