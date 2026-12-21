#include "RoMaBin.h"

#include "StereoTriangulator.h"

#include <QFile>
#include <QSaveFile>
#include <QtEndian>

#include <cstring>
#include <stdexcept>
#include <string>

namespace
{
	float readFloat32Le(const char* bytes)
	{
		quint32 value = 0;
		std::memcpy(&value, bytes, sizeof(value));
		value = qFromLittleEndian(value);
		float result = 0.0f;
		std::memcpy(&result, &value, sizeof(result));
		return result;
	}
}

std::vector<roma::Match2D> roma::loadMatchesBin(const QString& path)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
	{
		throw std::runtime_error(("Cannot open RoMa matches file: " + path).toStdString());
	}

	const QByteArray data = file.readAll();
	constexpr qsizetype recordSize = 16;
	if (data.isEmpty() || data.size() % recordSize != 0)
	{
		throw std::runtime_error(
			"RoMa .bin size must be a non-zero multiple of 16 bytes (float32 x1 y1 x2 y2).");
	}

	std::vector<Match2D> matches;
	matches.reserve(static_cast<std::size_t>(data.size() / recordSize));
	for (qsizetype offset = 0; offset < data.size(); offset += recordSize)
	{
		const char* record = data.constData() + offset;
		Match2D match;
		match.pointA = Eigen::Vector2d(readFloat32Le(record), readFloat32Le(record + 4));
		match.pointB = Eigen::Vector2d(readFloat32Le(record + 8), readFloat32Le(record + 12));
		if (!match.pointA.allFinite() || !match.pointB.allFinite())
		{
			throw std::runtime_error("RoMa .bin contains a non-finite pixel coordinate.");
		}
		matches.push_back(match);
	}
	return matches;
}

std::vector<geometry::Point3D> roma::triangulateMatches(
	const geometry::CameraCalibration& cameraA,
	const geometry::CameraCalibration& cameraB,
	const std::vector<Match2D>& matches,
	std::size_t* failedCount)
{
	std::vector<geometry::Point3D> points;
	points.reserve(matches.size());
	std::size_t failed = 0;
	for (const Match2D& match : matches)
	{
		try
		{
			points.push_back(geometry::StereoTriangulator::triangulate(
				cameraA, match.pointA, cameraB, match.pointB));
		}
		catch (const std::exception&)
		{
			++failed;
		}
	}

	if (failedCount != nullptr)
	{
		*failedCount = failed;
	}
	return points;
}

std::vector<geometry::Point3D> roma::filterInsideCylinder(
	const std::vector<geometry::Point3D>& points,
	const geometry::BoundingCylinder& cylinder,
	std::size_t* rejectedCount)
{
	if (!cylinder.isValid())
	{
		throw std::invalid_argument("Bounding cylinder must be valid before RoMa points can be filtered.");
	}

	std::vector<geometry::Point3D> filtered;
	filtered.reserve(points.size());
	std::size_t rejected = 0;
	for (const geometry::Point3D& point : points)
	{
		if (cylinder.contains(point))
		{
			filtered.push_back(point);
		}
		else
		{
			++rejected;
		}
	}

	if (rejectedCount != nullptr)
	{
		*rejectedCount = rejected;
	}
	return filtered;
}

void roma::exportXyz(const QString& path, const std::vector<geometry::Point3D>& points)
{
	if (points.empty())
	{
		throw std::runtime_error("No triangulated points to export.");
	}

	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
	{
		throw std::runtime_error(("Cannot create XYZ file: " + path).toStdString());
	}

	QByteArray content;
	content.reserve(static_cast<int>(points.size() * 48));
	for (const geometry::Point3D& point : points)
	{
		content += QByteArray::number(point.x(), 'f', 6);
		content += ' ';
		content += QByteArray::number(point.y(), 'f', 6);
		content += ' ';
		content += QByteArray::number(point.z(), 'f', 6);
		content += '\n';
	}

	if (file.write(content) != content.size() || !file.commit())
	{
		throw std::runtime_error(("Failed to write XYZ file: " + path).toStdString());
	}
}
