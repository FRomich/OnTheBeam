#include "Settings.h"

#include <QDate>
#include <QDateTime>
#include <QDebug>
#include <QSettings>
#include <QTime>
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

			const QString storedDate = settings.value("date").toString();
			QDateTime storedDateTime = QDateTime::fromString(storedDate, Qt::ISODate);
			if (!storedDateTime.isValid())
			{
				const QDate legacyDate = QDate::fromString(storedDate, Qt::ISODate);
				if (legacyDate.isValid())
				{
					storedDateTime = QDateTime(legacyDate, QTime(0, 0), Qt::LocalTime);
				}
			}
			if (!storedDateTime.isValid())
			{
				throw std::runtime_error("Missing or invalid calibration date/time.");
			}
			const geometry::CameraCalibration::DateTime calibrationDateTime{
				std::chrono::seconds{storedDateTime.toSecsSinceEpoch()}};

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
		settings.setValue("name", QString::fromStdString(calibration.name()));

		const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
			calibration.calibrationDateTime().time_since_epoch()).count();
		settings.setValue("date", QDateTime::fromSecsSinceEpoch(timestamp, Qt::UTC).toString(Qt::ISODate));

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
	}
	settings.endArray();
	settings.sync();

	if (settings.status() != QSettings::NoError)
	{
		throw settingsError("write", settings.status());
	}
}
