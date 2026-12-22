#include "RoMaCloud.h"

#include "StereoTriangulator.h"

#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{
	void sampleRgb(const QImage& image, const Eigen::Vector2d& pixel, int& red, int& green, int& blue)
	{
		const int x = std::clamp(
			static_cast<int>(std::lround(pixel.x())), 0, image.width() - 1);
		const int y = std::clamp(
			static_cast<int>(std::lround(pixel.y())), 0, image.height() - 1);
		const uchar* pixelBytes = image.constScanLine(y) + x * 3;
		red = pixelBytes[0];
		green = pixelBytes[1];
		blue = pixelBytes[2];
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
	const QImage image = colorImageA.format() == QImage::Format_RGB888
		? colorImageA
		: colorImageA.convertToFormat(QImage::Format_RGB888);
	std::vector<ColoredPoint> points;
	points.reserve(matches.size());
	std::size_t failed = 0;
	std::size_t outside = 0;
	const bool filterCylinder = cylinder.isValid();
	for (const Match2D& match : matches)
	{
		ColoredPoint colored;
		if (!geometry::StereoTriangulator::tryTriangulate(
			calibrationA, match.pointA, calibrationB, match.pointB, colored.point))
		{
			++failed;
			continue;
		}

		sampleRgb(image, match.pointA, colored.red, colored.green, colored.blue);
		if ((colored.red + colored.green + colored.blue) <= 6)
		{
			continue;
		}
		if (filterCylinder && !cylinder.contains(colored.point))
		{
			++outside;
			continue;
		}
		points.push_back(colored);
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
