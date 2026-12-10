#pragma once

#include "CameraIntrinsics.h"
#include "CameraPose.h"
#include "CameraResolution.h"

#include <chrono>
#include <stdexcept>
#include <string>
#include <utility>
#include <QUuid>

namespace geometry
{
	class CameraCalibration
	{
	public:
		using DateTime = std::chrono::sys_seconds;

		CameraCalibration(std::string name, CameraIntrinsics intrinsics, CameraPose pose,
			CameraResolution resolution, DateTime calibrationDateTime = currentDateTime())
			: m_name(std::move(name))
			, m_calibrationDateTime(calibrationDateTime)
			, m_intrinsics(std::move(intrinsics))
			, m_pose(std::move(pose))
			, m_resolution(std::move(resolution))
		{
			if (m_name.empty())
			{
				throw std::invalid_argument("CameraCalibration name must not be empty.");
			}
		}

		static DateTime currentDateTime()
		{
			return std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
		}

		const std::string& name() const noexcept { return m_name; }
		DateTime calibrationDateTime() const noexcept { return m_calibrationDateTime; }
		const CameraIntrinsics& intrinsics() const noexcept { return m_intrinsics; }
		const CameraPose& pose() const noexcept { return m_pose; }
		const CameraResolution& resolution() const noexcept { return m_resolution; }
		void saveXml(const QString& fileName) const;
		static CameraCalibration loadXml(const QString& fileName);

		void setName(std::string name)
		{
			if (name.empty())
			{
				throw std::invalid_argument("CameraCalibration name must not be empty.");
			}
			m_name = std::move(name);
		}

		void setCalibrationDateTime(DateTime dateTime) noexcept { m_calibrationDateTime = dateTime; }
		void setIntrinsics(CameraIntrinsics intrinsics) { m_intrinsics = std::move(intrinsics); }
		void setPose(CameraPose pose) { m_pose = std::move(pose); }
		void setResolution(CameraResolution resolution) { m_resolution = std::move(resolution); }
		void generateId() { id = QUuid::createUuid().toString().toStdString(); };


		bool operator==(const CameraCalibration& other) const
		{
			return m_name == other.m_name &&
				m_calibrationDateTime == other.m_calibrationDateTime;
		}

	private:
		std::string id;
		std::string m_name;
		DateTime m_calibrationDateTime;
		CameraIntrinsics m_intrinsics;
		CameraPose m_pose;
		CameraResolution m_resolution;
	};
}
