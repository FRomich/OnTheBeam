#include "RoMaCloud.h"

#include "StereoTriangulator.h"

#include <QColor>
#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{
	QColor sampleColor(const QImage& image, const Eigen::Vector2d& pixel)
	{
		const int x = std::clamp(
			static_cast<int>(std::lround(pixel.x())), 0, image.width() - 1);
		const int y = std::clamp(
			static_cast<int>(std::lround(pixel.y())), 0, image.height() - 1);
		return image.pixelColor(x, y);
	}

	bool isBlack(const roma::ColoredPoint& point)
	{
		return (point.red + point.green + point.blue) <= 6;
	}
}

std::vector<roma::ColoredPoint> roma::buildCloud(
	const geometry::CameraCalibration& calibrationA,
	const geometry::CameraCalibration& calibrationB,
	const std::vector<Match2D>& matches,
	const QImage& colorImageA,
	const geometry::BoundingCylinder& cylinder,
	std::size_t* failedCount,
	std::size_t* outsideCylinderCount)
{
	const QImage image = colorImageA.convertToFormat(QImage::Format_RGB888);
	std::vector<ColoredPoint> points;
	points.reserve(matches.size());
	std::size_t failed = 0;
	for (const Match2D& match : matches)
	{
		try
		{
			ColoredPoint colored;
			colored.point = geometry::StereoTriangulator::triangulate(
				calibrationA, match.pointA, calibrationB, match.pointB);
			const QColor color = sampleColor(image, match.pointA);
			colored.red = color.red();
			colored.green = color.green();
			colored.blue = color.blue();
			if (isBlack(colored))
			{
				continue;
			}
			points.push_back(colored);
		}
		catch (const std::exception&)
		{
			++failed;
		}
	}

	std::size_t outside = 0;
	if (cylinder.isValid())
	{
		std::vector<ColoredPoint> filtered;
		filtered.reserve(points.size());
		for (const ColoredPoint& point : points)
		{
			if (cylinder.contains(point.point))
			{
				filtered.push_back(point);
			}
			else
			{
				++outside;
			}
		}
		points.swap(filtered);
	}

	if (failedCount != nullptr)
	{
		*failedCount = failed;
	}
	if (outsideCylinderCount != nullptr)
	{
		*outsideCylinderCount = outside;
	}
	return points;
}

void roma::saveXyz(const QString& path, const std::vector<ColoredPoint>& points)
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
	content.reserve(static_cast<int>(points.size() * 64));
	for (const ColoredPoint& point : points)
	{
		content += QByteArray::number(point.point.x(), 'f', 6);
		content += ' ';
		content += QByteArray::number(point.point.y(), 'f', 6);
		content += ' ';
		content += QByteArray::number(point.point.z(), 'f', 6);
		content += ' ';
		content += QByteArray::number(point.red);
		content += ' ';
		content += QByteArray::number(point.green);
		content += ' ';
		content += QByteArray::number(point.blue);
		content += '\n';
	}

	if (file.write(content) != content.size() || !file.commit())
	{
		throw std::runtime_error(("Failed to write XYZ file: " + path).toStdString());
	}
}
