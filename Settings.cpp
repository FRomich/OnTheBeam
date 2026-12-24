#include "Settings.h"

#include "EngineLayout.h"

#include <QDebug>
#include <QSettings>
#include <QVariantList>

#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace
{
	double readDouble(QSettings& settings, const QString& key)
	{
		const QVariant value = settings.value(key);
		bool ok = false;
		const double result = value.toDouble(&ok);
		if (!value.isValid() || !ok || !std::isfinite(result))
		{
			throw std::runtime_error(("Missing or invalid setting: " + key).toStdString());
		}
		return result;
	}

	int readInt(QSettings& settings, const QString& key)
	{
		const QVariant value = settings.value(key);
		bool ok = false;
		const int result = value.toInt(&ok);
		if (!value.isValid() || !ok)
		{
			throw std::runtime_error(("Missing or invalid setting: " + key).toStdString());
		}
		return result;
	}

	std::runtime_error settingsError(const char* operation, QSettings::Status status)
	{
		return std::runtime_error(std::string("Failed to ") + operation + " camera calibrations in QSettings. Status: " +
			std::to_string(static_cast<int>(status)));
	}
}

std::vector<geometry::CameraCalibration> settings::Settings::loadCameraCalibrations() const
{
	QSettings settings;
	std::vector<geometry::CameraCalibration> calibrations;
	bool storedMatchKeys = false;
	const int calibrationCount = settings.beginReadArray("cameraCalibrations");
	for (int index = 0; index < calibrationCount; ++index)
	{
		settings.setArrayIndex(index);
		try
		{
			const QString name = settings.value("name").toString();
			if (name.isEmpty())
			{
				throw std::runtime_error("Missing camera name.");
			}
			const QString id = settings.value("id").toString();
			const QString cameraId = settings.value("cameraId").toString();
			const QString cameraUserDefinedName = settings.value("cameraUserDefinedName").toString();
			const QString cameraIpAddress = settings.value("cameraIpAddress").toString();
			const bool hasMatchCameraId = settings.contains("matchCameraId");
			storedMatchKeys = storedMatchKeys || hasMatchCameraId;
			const QString matchCameraId = settings.value("matchCameraId").toString();

			const geometry::CameraCalibration::DateTime calibrationDateTime =
				geometry::CameraCalibration::parseStoredDateTime(settings.value("date").toString());

			const geometry::CameraIntrinsics intrinsics(
				readDouble(settings, "intrinsics/fx"),
				readDouble(settings, "intrinsics/fy"),
				readDouble(settings, "intrinsics/cx"),
				readDouble(settings, "intrinsics/cy"),
				geometry::CameraIntrinsics::RadialDistortion(
					readDouble(settings, "intrinsics/k1"),
					readDouble(settings, "intrinsics/k2"),
					readDouble(settings, "intrinsics/k3")),
				geometry::CameraIntrinsics::TangentialDistortion(
					readDouble(settings, "intrinsics/p1"),
					readDouble(settings, "intrinsics/p2")));

			const QVariant poseValue = settings.value("pose/cameraToWorld");
			const QVariantList poseCoefficients = poseValue.toList();
			if (!poseValue.isValid() || poseCoefficients.size() != 16)
			{
				throw std::runtime_error("Camera pose must contain 16 matrix coefficients.");
			}
			geometry::CameraPose::Transform cameraToWorld = geometry::CameraPose::Transform::Identity();
			for (int row = 0; row < 4; ++row)
			{
				for (int column = 0; column < 4; ++column)
				{
					bool ok = false;
					const double coefficient = poseCoefficients.at(row * 4 + column).toDouble(&ok);
					if (!ok || !std::isfinite(coefficient))
					{
						throw std::runtime_error("Camera pose contains an invalid matrix coefficient.");
					}
					cameraToWorld.matrix()(row, column) = coefficient;
				}
			}
			const geometry::CameraPose pose(cameraToWorld);

			const geometry::CameraResolution resolution(
				readInt(settings, "resolution/widthMax"),
				readInt(settings, "resolution/heightMax"),
				readInt(settings, "resolution/offsetX"),
				readInt(settings, "resolution/offsetY"),
				readInt(settings, "resolution/width"),
				readInt(settings, "resolution/height"));

			const bool hasPoints = settings.contains("points/redX");
			const bool hasDistances = settings.contains("distances/redGreen");
			geometry::CameraCalibration::TargetPoints targetPoints{};
			geometry::CameraCalibration::TargetDistances targetDistances;
			if (hasPoints)
			{
				targetPoints = {{
					{readDouble(settings, "points/redX"), readDouble(settings, "points/redY")},
					{readDouble(settings, "points/greenX"), readDouble(settings, "points/greenY")},
					{readDouble(settings, "points/blueX"), readDouble(settings, "points/blueY")},
					{readDouble(settings, "points/whiteX"), readDouble(settings, "points/whiteY")}}};
			}
			if (hasDistances)
			{
				targetDistances.redGreen = readDouble(settings, "distances/redGreen");
				targetDistances.redBlue = readDouble(settings, "distances/redBlue");
				targetDistances.redWhite = readDouble(settings, "distances/redWhite");
				targetDistances.greenBlue = readDouble(settings, "distances/greenBlue");
				targetDistances.greenWhite = readDouble(settings, "distances/greenWhite");
				targetDistances.blueWhite = readDouble(settings, "distances/blueWhite");
			}

			const QByteArray utf8Name = name.toUtf8();
			const QByteArray utf8Id = id.toUtf8();
			calibrations.emplace_back(
				std::string(utf8Name.constData(), static_cast<std::size_t>(utf8Name.size())),
				intrinsics, pose, resolution, calibrationDateTime,
				std::string(utf8Id.constData(), static_cast<std::size_t>(utf8Id.size())));
			const QByteArray utf8CameraId = cameraId.toUtf8();
			calibrations.back().setCameraId(
				std::string(utf8CameraId.constData(), static_cast<std::size_t>(utf8CameraId.size())));
			const QByteArray utf8CameraName = cameraUserDefinedName.toUtf8();
			calibrations.back().setCameraUserDefinedName(
				std::string(utf8CameraName.constData(), static_cast<std::size_t>(utf8CameraName.size())));
			const QByteArray utf8CameraIp = cameraIpAddress.toUtf8();
			calibrations.back().setCameraIpAddress(
				std::string(utf8CameraIp.constData(), static_cast<std::size_t>(utf8CameraIp.size())));
			if (hasMatchCameraId)
			{
				const QByteArray utf8MatchCameraId = matchCameraId.toUtf8();
				calibrations.back().setMatchCameraId(
					std::string(utf8MatchCameraId.constData(), static_cast<std::size_t>(utf8MatchCameraId.size())));
			}
			if (hasPoints)
			{
				calibrations.back().setTargetPoints(targetPoints);
			}
			if (hasDistances)
			{
				calibrations.back().setTargetDistances(targetDistances);
			}
		}
		catch (const std::exception& exception)
		{
			qWarning().noquote() << "Skipping invalid camera calibration at index" << index << ":" << exception.what();
		}
	}
	settings.endArray();

	if (settings.status() != QSettings::NoError)
	{
		throw settingsError("read", settings.status());
	}

	if (!storedMatchKeys)
	{
		std::vector<geometry::CameraCalibration*> assignedCalibrations;
		for (geometry::CameraCalibration& calibration : calibrations)
		{
			if (!calibration.cameraId().empty())
			{
				assignedCalibrations.push_back(&calibration);
			}
		}
		for (std::size_t index = 0; index + 1 < assignedCalibrations.size(); index += 2)
		{
			assignedCalibrations[index + 1]->setMatchCameraId(assignedCalibrations[index]->cameraId());
		}
	}

	for (std::size_t index = 0; index < calibrations.size(); ++index)
	{
		geometry::CameraCalibration& calibration = calibrations[index];
		if (calibration.cameraId().empty() || calibration.matchCameraId().empty())
		{
			continue;
		}

		for (std::size_t partnerIndex = 0; partnerIndex < calibrations.size(); ++partnerIndex)
		{
			geometry::CameraCalibration& partner = calibrations[partnerIndex];
			if (partner.cameraId() == calibration.matchCameraId() &&
				partner.matchCameraId() == calibration.cameraId() &&
				index < partnerIndex)
			{
				calibration.setMatchCameraId({});
			}
		}
	}
	return calibrations;
}

void settings::Settings::saveCameraCalibrations(
	const std::vector<geometry::CameraCalibration>& calibrations) const
{
	if (calibrations.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
	{
		throw std::length_error("Too many camera calibrations to store in QSettings.");
	}

	QSettings settings;
	settings.remove("cameraCalibrations");
	settings.beginWriteArray("cameraCalibrations", static_cast<int>(calibrations.size()));
	for (std::size_t index = 0; index < calibrations.size(); ++index)
	{
		settings.setArrayIndex(static_cast<int>(index));
		const geometry::CameraCalibration& calibration = calibrations[index];
		settings.setValue("id", QString::fromStdString(calibration.id()));
		settings.setValue("cameraId", QString::fromStdString(calibration.cameraId()));
		settings.setValue("cameraUserDefinedName", QString::fromStdString(calibration.cameraUserDefinedName()));
		settings.setValue("cameraIpAddress", QString::fromStdString(calibration.cameraIpAddress()));
		settings.setValue("matchCameraId", QString::fromStdString(calibration.matchCameraId()));
		settings.setValue("name", QString::fromStdString(calibration.name()));

		settings.setValue("date",
			geometry::CameraCalibration::formatUtcDateTime(calibration.calibrationDateTime()));

		const geometry::CameraIntrinsics& intrinsics = calibration.intrinsics();
		settings.setValue("intrinsics/fx", intrinsics.fx());
		settings.setValue("intrinsics/fy", intrinsics.fy());
		settings.setValue("intrinsics/cx", intrinsics.cx());
		settings.setValue("intrinsics/cy", intrinsics.cy());
		settings.setValue("intrinsics/k1", intrinsics.k1());
		settings.setValue("intrinsics/k2", intrinsics.k2());
		settings.setValue("intrinsics/k3", intrinsics.k3());
		settings.setValue("intrinsics/p1", intrinsics.p1());
		settings.setValue("intrinsics/p2", intrinsics.p2());

		QVariantList poseCoefficients;
		const auto& poseMatrix = calibration.pose().cameraToWorld().matrix();
		for (int row = 0; row < 4; ++row)
		{
			for (int column = 0; column < 4; ++column)
			{
				poseCoefficients.append(poseMatrix(row, column));
			}
		}
		settings.setValue("pose/cameraToWorld", poseCoefficients);

		const geometry::CameraResolution& resolution = calibration.resolution();
		settings.setValue("resolution/widthMax", resolution.widthMax());
		settings.setValue("resolution/heightMax", resolution.heightMax());
		settings.setValue("resolution/offsetX", resolution.offsetX());
		settings.setValue("resolution/offsetY", resolution.offsetY());
		settings.setValue("resolution/width", resolution.width());
		settings.setValue("resolution/height", resolution.height());

		if (calibration.targetPoints())
		{
			const geometry::CameraCalibration::TargetPoints& points = *calibration.targetPoints();
			settings.setValue("points/redX", points[0].x());
			settings.setValue("points/redY", points[0].y());
			settings.setValue("points/greenX", points[1].x());
			settings.setValue("points/greenY", points[1].y());
			settings.setValue("points/blueX", points[2].x());
			settings.setValue("points/blueY", points[2].y());
			settings.setValue("points/whiteX", points[3].x());
			settings.setValue("points/whiteY", points[3].y());
		}
		if (calibration.targetDistances())
		{
			const geometry::CameraCalibration::TargetDistances& distances = *calibration.targetDistances();
			settings.setValue("distances/redGreen", distances.redGreen);
			settings.setValue("distances/redBlue", distances.redBlue);
			settings.setValue("distances/redWhite", distances.redWhite);
			settings.setValue("distances/greenBlue", distances.greenBlue);
			settings.setValue("distances/greenWhite", distances.greenWhite);
			settings.setValue("distances/blueWhite", distances.blueWhite);
		}
	}
	settings.endArray();
	settings.sync();

	if (settings.status() != QSettings::NoError)
	{
		throw settingsError("write", settings.status());
	}
}

geometry::BoundingCylinder settings::Settings::loadBoundingCylinder() const
{
	QSettings settings;
	if (!settings.contains("boundingCylinder/radius"))
	{
		return {};
	}

	try
	{
		const double length = settings.contains("boundingCylinder/length")
			? readDouble(settings, "boundingCylinder/length")
			: 2000.0;
		return geometry::BoundingCylinder(
			geometry::Point3D(
				readDouble(settings, "boundingCylinder/axisPoint/x"),
				readDouble(settings, "boundingCylinder/axisPoint/y"),
				readDouble(settings, "boundingCylinder/axisPoint/z")),
			geometry::BoundingCylinder::Vector(
				readDouble(settings, "boundingCylinder/axisDirection/x"),
				readDouble(settings, "boundingCylinder/axisDirection/y"),
				readDouble(settings, "boundingCylinder/axisDirection/z")),
			readDouble(settings, "boundingCylinder/radius"),
			length);
	}
	catch (const std::exception& exception)
	{
		throw std::runtime_error(std::string("Failed to read bounding cylinder from QSettings: ") +
			exception.what());
	}
}

void settings::Settings::saveBoundingCylinder(const geometry::BoundingCylinder& cylinder) const
{
	if (!cylinder.isValid())
	{
		throw std::invalid_argument("Bounding cylinder must be valid before it can be saved.");
	}

	QSettings settings;
	settings.setValue("boundingCylinder/axisPoint/x", cylinder.axisPoint().x());
	settings.setValue("boundingCylinder/axisPoint/y", cylinder.axisPoint().y());
	settings.setValue("boundingCylinder/axisPoint/z", cylinder.axisPoint().z());
	settings.setValue("boundingCylinder/axisDirection/x", cylinder.axisDirection().x());
	settings.setValue("boundingCylinder/axisDirection/y", cylinder.axisDirection().y());
	settings.setValue("boundingCylinder/axisDirection/z", cylinder.axisDirection().z());
	settings.setValue("boundingCylinder/radius", cylinder.radius());
	settings.setValue("boundingCylinder/length", cylinder.length());
	settings.sync();

	if (settings.status() != QSettings::NoError)
	{
		throw std::runtime_error(std::string("Failed to write bounding cylinder to QSettings. Status: ") +
			std::to_string(static_cast<int>(settings.status())));
	}
}

RoMaSettings settings::Settings::loadRoMaSettings() const
{
	RoMaSettings romaSettings;
	QSettings settings;
	if (!settings.contains("roma/mode") &&
		!settings.contains("roma/maxMatches") &&
		!settings.contains("roma/minOverlap"))
	{
		return romaSettings;
	}

	const QString mode = settings.value("roma/mode", romaSettings.mode).toString();
	if (EngineLayout::modes().contains(mode))
	{
		romaSettings.mode = mode;
	}

	bool maxMatchesOk = false;
	const int maxMatches = settings.value("roma/maxMatches", romaSettings.maxMatches).toInt(&maxMatchesOk);
	if (maxMatchesOk && maxMatches > 0)
	{
		romaSettings.maxMatches = maxMatches;
	}

	bool minOverlapOk = false;
	const float minOverlap = settings.value("roma/minOverlap", romaSettings.minOverlap).toFloat(&minOverlapOk);
	if (minOverlapOk && std::isfinite(minOverlap) && minOverlap >= 0.0f && minOverlap <= 1.0f)
	{
		romaSettings.minOverlap = minOverlap;
	}

	return romaSettings;
}

void settings::Settings::saveRoMaSettings(const RoMaSettings& romaSettings) const
{
	if (!EngineLayout::modes().contains(romaSettings.mode))
	{
		throw std::invalid_argument("RoMa mode is invalid.");
	}
	if (romaSettings.maxMatches <= 0)
	{
		throw std::invalid_argument("RoMa maxMatches must be positive.");
	}
	if (!std::isfinite(romaSettings.minOverlap) ||
		romaSettings.minOverlap < 0.0f ||
		romaSettings.minOverlap > 1.0f)
	{
		throw std::invalid_argument("RoMa minOverlap must be in range [0, 1].");
	}

	QSettings settings;
	settings.setValue("roma/mode", romaSettings.mode);
	settings.setValue("roma/maxMatches", romaSettings.maxMatches);
	settings.setValue("roma/minOverlap", romaSettings.minOverlap);
	settings.sync();

	if (settings.status() != QSettings::NoError)
	{
		throw std::runtime_error(std::string("Failed to write RoMa settings to QSettings. Status: ") +
			std::to_string(static_cast<int>(settings.status())));
	}
}
