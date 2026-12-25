#pragma once

#include "CameraIntrinsics.h"
#include "CameraPose.h"
#include "CameraResolution.h"

#include <Eigen/Core>

#include <array>
#include <chrono>
#include <optional>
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
		using TargetPoints = std::array<Eigen::Vector2d, 4>;

		struct TargetDistances
		{
			double redGreen = 0.0;
			double redBlue = 0.0;
			double redWhite = 0.0;
			double greenBlue = 0.0;
			double greenWhite = 0.0;
			double blueWhite = 0.0;
		};

		CameraCalibration(std::string name, CameraIntrinsics intrinsics, CameraPose pose,
			CameraResolution resolution, DateTime calibrationDateTime = currentDateTime(),
			std::string id = {})
			: m_id(std::move(id))
			, m_name(std::move(name))
			, m_calibrationDateTime(calibrationDateTime)
			, m_intrinsics(std::move(intrinsics))
			, m_pose(std::move(pose))
			, m_resolution(std::move(resolution))
		{
			if (m_name.empty())
			{
				throw std::invalid_argument("CameraCalibration name must not be empty.");
			}
			if (m_id.empty())
			{
				generateId();
			}
		}

		static DateTime currentDateTime()
		{
			return std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
		}

		const std::string& id() const noexcept { return m_id; }
		const std::string& cameraId() const noexcept { return m_cameraId; }
		const std::string& cameraUserDefinedName() const noexcept { return m_cameraUserDefinedName; }
		const std::string& cameraIpAddress() const noexcept { return m_cameraIpAddress; }
		const std::string& matchCameraId() const noexcept { return m_matchCameraId; }
		const std::string& name() const noexcept { return m_name; }
		DateTime calibrationDateTime() const noexcept { return m_calibrationDateTime; }
		const CameraIntrinsics& intrinsics() const noexcept { return m_intrinsics; }
		const CameraPose& pose() const noexcept { return m_pose; }
		const CameraResolution& resolution() const noexcept { return m_resolution; }
		const std::optional<TargetPoints>& targetPoints() const noexcept { return m_targetPoints; }
		const std::optional<TargetDistances>& targetDistances() const noexcept { return m_targetDistances; }
		void saveXml(const QString& fileName) const;
		static CameraCalibration loadXml(const QString& fileName);
		static QString formatUtcDateTime(DateTime dateTime);
		static DateTime parseStoredDateTime(const QString& text);

		void setCameraId(std::string cameraId) { m_cameraId = std::move(cameraId); }
		void setCameraUserDefinedName(std::string name) { m_cameraUserDefinedName = std::move(name); }
		void setCameraIpAddress(std::string ipAddress) { m_cameraIpAddress = std::move(ipAddress); }
		void setMatchCameraId(std::string matchCameraId) { m_matchCameraId = std::move(matchCameraId); }
		void setIntrinsics(CameraIntrinsics intrinsics) { m_intrinsics = std::move(intrinsics); }
		void setPose(CameraPose pose) { m_pose = std::move(pose); }
		void setResolution(CameraResolution resolution) { m_resolution = std::move(resolution); }
		void setTargetPoints(TargetPoints points);
		void setTargetDistances(TargetDistances distances);
		void generateId() { m_id = QUuid::createUuid().toString().toStdString(); }

		bool hasSameId(const CameraCalibration& other) const noexcept
		{
			return m_id == other.m_id;
		}

		bool operator==(const CameraCalibration& other) const noexcept
		{
			return m_id == other.m_id && m_cameraId == other.m_cameraId &&
				m_cameraUserDefinedName == other.m_cameraUserDefinedName &&
				m_cameraIpAddress == other.m_cameraIpAddress &&
				m_matchCameraId == other.m_matchCameraId &&
				m_name == other.m_name &&
				m_calibrationDateTime == other.m_calibrationDateTime &&
				m_intrinsics == other.m_intrinsics &&
				m_pose == other.m_pose &&
				m_resolution == other.m_resolution &&
				m_targetPoints == other.m_targetPoints &&
				targetDistancesEqual(m_targetDistances, other.m_targetDistances);
		}

		bool operator!=(const CameraCalibration& other) const noexcept
		{
			return !(*this == other);
		}

	private:
		static bool targetDistancesEqual(const std::optional<TargetDistances>& left,
			const std::optional<TargetDistances>& right) noexcept
		{
			if (left.has_value() != right.has_value())
			{
				return false;
			}
			if (!left.has_value())
			{
				return true;
			}
			return left->redGreen == right->redGreen &&
				left->redBlue == right->redBlue &&
				left->redWhite == right->redWhite &&
				left->greenBlue == right->greenBlue &&
				left->greenWhite == right->greenWhite &&
				left->blueWhite == right->blueWhite;
		}

		std::string m_id;
		std::string m_cameraId;
		std::string m_cameraUserDefinedName;
		std::string m_cameraIpAddress;
		std::string m_matchCameraId;
		std::string m_name;
		DateTime m_calibrationDateTime;
		CameraIntrinsics m_intrinsics;
		CameraPose m_pose;
		CameraResolution m_resolution;
		std::optional<TargetPoints> m_targetPoints;
		std::optional<TargetDistances> m_targetDistances;
	};
}
