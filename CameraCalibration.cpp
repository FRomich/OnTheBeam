#include "CameraCalibration.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringList>
#include <QTime>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

namespace
{
	std::runtime_error xmlError(const QString& fileName, const QString& reason)
	{
		return std::runtime_error((QStringLiteral("Camera calibration XML error in '%1': %2")
			.arg(fileName, reason)).toStdString());
	}

	int readIntAttribute(const QXmlStreamReader& reader, const QString& name)
	{
		const auto attribute = reader.attributes().value(name);
		bool ok = false;
		const int value = attribute.toInt(&ok);
		if (attribute.isNull() || !ok)
		{
			throw std::runtime_error(QStringLiteral("Element <%1> requires a valid '%2' integer attribute.")
				.arg(reader.name(), name).toStdString());
		}
		return value;
	}

	double readFiniteDouble(const QString& text, const QString& description)
	{
		bool ok = false;
		const double value = text.toDouble(&ok);
		if (!ok || !std::isfinite(value))
		{
			throw std::runtime_error(QStringLiteral("Invalid finite number for %1.").arg(description).toStdString());
		}
		return value;
	}

	void requireEmptyElement(QXmlStreamReader& reader)
	{
		const QString text = reader.readElementText(QXmlStreamReader::ErrorOnUnexpectedElement).trimmed();
		if (reader.hasError())
		{
			throw std::runtime_error(reader.errorString().toStdString());
		}
		if (!text.isEmpty())
		{
			throw std::runtime_error(QStringLiteral("Element <%1> must be empty.")
				.arg(reader.name()).toStdString());
		}
	}

	double readFiniteAttribute(const QXmlStreamReader& reader, const QString& name)
	{
		const auto attribute = reader.attributes().value(name);
		bool ok = false;
		const double value = attribute.toDouble(&ok);
		if (attribute.isNull() || !ok || !std::isfinite(value))
		{
			throw std::runtime_error(QStringLiteral("Element <%1> requires a finite '%2' attribute.")
				.arg(reader.name(), name).toStdString());
		}
		return value;
	}

	void validateTargetPoints(const geometry::CameraCalibration::TargetPoints& points)
	{
		for (const Eigen::Vector2d& point : points)
		{
			if (!point.allFinite())
			{
				throw std::invalid_argument("Target points must have finite coordinates.");
			}
		}
	}

	void validateTargetDistances(const geometry::CameraCalibration::TargetDistances& distances)
	{
		const std::array<double, 6> values{
			distances.redGreen, distances.redBlue, distances.redWhite,
			distances.greenBlue, distances.greenWhite, distances.blueWhite};
		for (double distance : values)
		{
			if (!std::isfinite(distance) || distance <= 0.0)
			{
				throw std::invalid_argument("Target distances must be finite and greater than zero.");
			}
		}
	}

	std::optional<std::size_t> targetPointIndex(const QString& name)
	{
		if (name == QStringLiteral("red"))
		{
			return 0;
		}
		if (name == QStringLiteral("green"))
		{
			return 1;
		}
		if (name == QStringLiteral("blue"))
		{
			return 2;
		}
		if (name == QStringLiteral("white"))
		{
			return 3;
		}
		return std::nullopt;
	}

	void writeTargetPoints(QXmlStreamWriter& writer, const geometry::CameraCalibration::TargetPoints& points)
	{
		static const std::array<QString, 4> names{
			QStringLiteral("red"), QStringLiteral("green"), QStringLiteral("blue"), QStringLiteral("white")};
		writer.writeStartElement(QStringLiteral("Points"));
		for (std::size_t index = 0; index < points.size(); ++index)
		{
			writer.writeEmptyElement(QStringLiteral("Point"));
			writer.writeAttribute(QStringLiteral("name"), names[index]);
			writer.writeAttribute(QStringLiteral("x"),
				QString::number(points[index].x(), 'g', std::numeric_limits<double>::max_digits10));
			writer.writeAttribute(QStringLiteral("y"),
				QString::number(points[index].y(), 'g', std::numeric_limits<double>::max_digits10));
		}
		writer.writeEndElement();
	}

	void writeTargetDistances(QXmlStreamWriter& writer, const geometry::CameraCalibration::TargetDistances& distances)
	{
		const std::array<std::pair<QString, double>, 6> values{{
			{QStringLiteral("redGreen"), distances.redGreen},
			{QStringLiteral("redBlue"), distances.redBlue},
			{QStringLiteral("redWhite"), distances.redWhite},
			{QStringLiteral("greenBlue"), distances.greenBlue},
			{QStringLiteral("greenWhite"), distances.greenWhite},
			{QStringLiteral("blueWhite"), distances.blueWhite}}};
		writer.writeStartElement(QStringLiteral("Distances"));
		writer.writeAttribute(QStringLiteral("unit"), QStringLiteral("mm"));
		for (const auto& distance : values)
		{
			writer.writeEmptyElement(QStringLiteral("Distance"));
			writer.writeAttribute(QStringLiteral("pair"), distance.first);
			writer.writeAttribute(QStringLiteral("value"),
				QString::number(distance.second, 'g', std::numeric_limits<double>::max_digits10));
		}
		writer.writeEndElement();
	}

	geometry::CameraCalibration::TargetPoints readTargetPoints(QXmlStreamReader& reader)
	{
		geometry::CameraCalibration::TargetPoints points{};
		std::array<bool, 4> seen{};
		while (reader.readNextStartElement())
		{
			if (reader.name() != QStringLiteral("Point"))
			{
				throw std::runtime_error("<Points> must contain only <Point> elements.");
			}
			const QString name = reader.attributes().value(QStringLiteral("name")).toString();
			const std::optional<std::size_t> index = targetPointIndex(name);
			if (!index)
			{
				throw std::runtime_error("<Point> name must be red, green, blue or white.");
			}
			if (seen[*index])
			{
				throw std::runtime_error("Duplicate <Point> name.");
			}
			points[*index] = Eigen::Vector2d(
				readFiniteAttribute(reader, QStringLiteral("x")),
				readFiniteAttribute(reader, QStringLiteral("y")));
			seen[*index] = true;
			requireEmptyElement(reader);
		}
		if (reader.hasError())
		{
			throw std::runtime_error(reader.errorString().toStdString());
		}
		for (bool pointSeen : seen)
		{
			if (!pointSeen)
			{
				throw std::runtime_error("<Points> must contain red, green, blue and white.");
			}
		}
		validateTargetPoints(points);
		return points;
	}

	geometry::CameraCalibration::TargetDistances readTargetDistances(QXmlStreamReader& reader)
	{
		if (reader.attributes().value(QStringLiteral("unit")) != QStringLiteral("mm"))
		{
			throw std::runtime_error("<Distances> must use millimetres.");
		}

		geometry::CameraCalibration::TargetDistances distances;
		std::array<bool, 6> seen{};
		while (reader.readNextStartElement())
		{
			if (reader.name() != QStringLiteral("Distance"))
			{
				throw std::runtime_error("<Distances> must contain only <Distance> elements.");
			}
			const QString pair = reader.attributes().value(QStringLiteral("pair")).toString();
			const double value = readFiniteAttribute(reader, QStringLiteral("value"));
			std::size_t index = 6;
			if (pair == QStringLiteral("redGreen"))
			{
				index = 0;
				distances.redGreen = value;
			}
			else if (pair == QStringLiteral("redBlue"))
			{
				index = 1;
				distances.redBlue = value;
			}
			else if (pair == QStringLiteral("redWhite"))
			{
				index = 2;
				distances.redWhite = value;
			}
			else if (pair == QStringLiteral("greenBlue"))
			{
				index = 3;
				distances.greenBlue = value;
			}
			else if (pair == QStringLiteral("greenWhite"))
			{
				index = 4;
				distances.greenWhite = value;
			}
			else if (pair == QStringLiteral("blueWhite"))
			{
				index = 5;
				distances.blueWhite = value;
			}
			else
			{
				throw std::runtime_error("<Distance> pair is unknown.");
			}
			if (seen[index])
			{
				throw std::runtime_error("Duplicate <Distance> pair.");
			}
			seen[index] = true;
			requireEmptyElement(reader);
		}
		if (reader.hasError())
		{
			throw std::runtime_error(reader.errorString().toStdString());
		}
		for (bool distanceSeen : seen)
		{
			if (!distanceSeen)
			{
				throw std::runtime_error("<Distances> must contain all six target distances.");
			}
		}
		validateTargetDistances(distances);
		return distances;
	}
}

namespace geometry
{
	QString CameraCalibration::formatUtcDateTime(DateTime dateTime)
	{
		const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
			dateTime.time_since_epoch()).count();
		return QDateTime::fromSecsSinceEpoch(timestamp, Qt::UTC).toString(Qt::ISODate);
	}

	CameraCalibration::DateTime CameraCalibration::parseStoredDateTime(const QString& text)
	{
		const QString stored = text.trimmed();
		QDateTime dateTime = QDateTime::fromString(stored, Qt::ISODate);
		if (dateTime.isValid())
		{
			if (stored.size() == 10)
			{
				dateTime = QDateTime(dateTime.date(), QTime(0, 0), Qt::LocalTime);
				return DateTime{std::chrono::seconds{dateTime.toSecsSinceEpoch()}};
			}
			const bool hasTimeZone = stored.endsWith(QLatin1Char('Z'), Qt::CaseInsensitive)
				|| stored.contains(QLatin1Char('+'))
				|| stored.lastIndexOf(QLatin1Char('-')) > 7;
			if (!hasTimeZone)
			{
				dateTime = QDateTime(dateTime.date(), dateTime.time(), Qt::UTC);
			}
			return DateTime{std::chrono::seconds{dateTime.toSecsSinceEpoch()}};
		}

		const QString legacyFormat = QStringLiteral("dd-MM-yyyy HH:mm:ss");
		dateTime = QDateTime::fromString(stored, legacyFormat);
		if (dateTime.isValid() && dateTime.toString(legacyFormat) == stored)
		{
			dateTime = QDateTime(dateTime.date(), dateTime.time(), Qt::LocalTime);
			return DateTime{std::chrono::seconds{dateTime.toSecsSinceEpoch()}};
		}

		const QDate legacyDate = QDate::fromString(stored, Qt::ISODate);
		if (legacyDate.isValid())
		{
			dateTime = QDateTime(legacyDate, QTime(0, 0), Qt::LocalTime);
			return DateTime{std::chrono::seconds{dateTime.toSecsSinceEpoch()}};
		}

		throw std::runtime_error("Missing or invalid calibration date/time.");
	}

	void CameraCalibration::setTargetPoints(TargetPoints points)
	{
		validateTargetPoints(points);
		m_targetPoints = std::move(points);
	}

	void CameraCalibration::setTargetDistances(TargetDistances distances)
	{
		validateTargetDistances(distances);
		m_targetDistances = distances;
	}

	void CameraCalibration::saveXml(const QString& fileName) const
	{
		QSaveFile file(fileName);
		if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
		{
			throw xmlError(fileName, file.errorString());
		}

		QXmlStreamWriter writer(&file);
		writer.setAutoFormatting(true);
		writer.writeStartDocument();
		writer.writeStartElement(QStringLiteral("CameraCalibration"));
		writer.writeAttribute(QStringLiteral("version"), QStringLiteral("1"));
		writer.writeAttribute(QStringLiteral("id"), QString::fromStdString(id()));
		if (!cameraId().empty())
		{
			writer.writeAttribute(QStringLiteral("cameraId"), QString::fromStdString(cameraId()));
		}
		if (!cameraUserDefinedName().empty())
		{
			writer.writeAttribute(QStringLiteral("cameraUserDefinedName"),
				QString::fromStdString(cameraUserDefinedName()));
		}
		if (!cameraIpAddress().empty())
		{
			writer.writeAttribute(QStringLiteral("cameraIpAddress"),
				QString::fromStdString(cameraIpAddress()));
		}
		if (!matchCameraId().empty())
		{
			writer.writeAttribute(QStringLiteral("matchCameraId"),
				QString::fromStdString(matchCameraId()));
		}
		writer.writeTextElement(QStringLiteral("Name"), QString::fromStdString(name()));

		writer.writeTextElement(QStringLiteral("DateTime"),
			formatUtcDateTime(calibrationDateTime()));

		writer.writeStartElement(QStringLiteral("Camera"));
		intrinsics().writeXml(writer);
		writer.writeEndElement();

		const CameraResolution& cameraResolution = resolution();
		writer.writeEmptyElement(QStringLiteral("Resolution"));
		writer.writeAttribute(QStringLiteral("widthMax"), QString::number(cameraResolution.widthMax()));
		writer.writeAttribute(QStringLiteral("heightMax"), QString::number(cameraResolution.heightMax()));
		writer.writeAttribute(QStringLiteral("width"), QString::number(cameraResolution.width()));
		writer.writeAttribute(QStringLiteral("height"), QString::number(cameraResolution.height()));
		writer.writeAttribute(QStringLiteral("offsetX"), QString::number(cameraResolution.offsetX()));
		writer.writeAttribute(QStringLiteral("offsetY"), QString::number(cameraResolution.offsetY()));

		writer.writeStartElement(QStringLiteral("Pose"));
		writer.writeAttribute(QStringLiteral("convention"), QStringLiteral("cameraToWorld"));
		const auto& poseMatrix = pose().cameraToWorld().matrix();
		for (int row = 0; row < 4; ++row)
		{
			writer.writeEmptyElement(QStringLiteral("Row"));
			QStringList values;
			for (int column = 0; column < 4; ++column)
			{
				values.append(QString::number(poseMatrix(row, column), 'g',
					std::numeric_limits<double>::max_digits10));
			}
			writer.writeAttribute(QStringLiteral("values"), values.join(QLatin1Char(' ')));
		}
		writer.writeEndElement();
		if (targetPoints())
		{
			writeTargetPoints(writer, *targetPoints());
		}
		if (targetDistances())
		{
			writeTargetDistances(writer, *targetDistances());
		}
		writer.writeEndElement();
		writer.writeEndDocument();

		if (writer.hasError())
		{
			const QString reason = file.errorString().isEmpty()
				? QStringLiteral("Failed to write the document.") : file.errorString();
			file.cancelWriting();
			throw xmlError(fileName, reason);
		}
		if (!file.commit())
		{
			throw xmlError(fileName, file.errorString());
		}
	}

	CameraCalibration CameraCalibration::loadXml(const QString& fileName)
	{
		QFile file(fileName);
		if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
		{
			throw xmlError(fileName, file.errorString());
		}

		QXmlStreamReader reader(&file);
		if (!reader.readNextStartElement() || reader.name() != QStringLiteral("CameraCalibration"))
		{
			throw xmlError(fileName, QStringLiteral("Expected a <CameraCalibration> root element."));
		}

		try
		{
			if (reader.attributes().value(QStringLiteral("version")) != QStringLiteral("1"))
			{
				throw std::runtime_error("Unsupported or missing camera calibration XML version.");
			}

			std::string calibrationId;
			const auto idAttribute = reader.attributes().value(QStringLiteral("id"));
			if (!idAttribute.isNull())
			{
				const QString id = idAttribute.toString();
				if (id.isEmpty())
				{
					throw std::runtime_error("Camera calibration id must not be empty.");
				}
				calibrationId = id.toStdString();
			}
			const std::string cameraId = reader.attributes().value(QStringLiteral("cameraId")).toString().toStdString();
			const std::string cameraUserDefinedName = reader.attributes()
				.value(QStringLiteral("cameraUserDefinedName")).toString().toStdString();
			const std::string cameraIpAddress = reader.attributes()
				.value(QStringLiteral("cameraIpAddress")).toString().toStdString();
			const std::string matchCameraId = reader.attributes()
				.value(QStringLiteral("matchCameraId")).toString().toStdString();

			std::optional<QString> calibrationName;
			std::optional<DateTime> calibrationDateTime;
			std::optional<CameraIntrinsics> cameraIntrinsics;
			std::optional<CameraResolution> cameraResolution;
			std::optional<CameraPose> cameraPose;
			std::optional<TargetPoints> targetPoints;
			std::optional<TargetDistances> targetDistances;

			while (reader.readNextStartElement())
			{
				const QStringView elementName = reader.name();
				if (elementName == u"Name")
				{
					if (calibrationName)
					{
						throw std::runtime_error("Duplicate <Name> element.");
					}
					calibrationName = reader.readElementText(QXmlStreamReader::ErrorOnUnexpectedElement);
					if (reader.hasError())
					{
						throw std::runtime_error(reader.errorString().toStdString());
					}
					if (calibrationName->trimmed().isEmpty())
					{
						throw std::runtime_error("Camera calibration name must not be empty.");
					}
				}
				else if (elementName == u"DateTime")
				{
					if (calibrationDateTime)
					{
						throw std::runtime_error("Duplicate <DateTime> element.");
					}
					const QString dateTimeText = reader.readElementText(QXmlStreamReader::ErrorOnUnexpectedElement).trimmed();
					if (reader.hasError())
					{
						throw std::runtime_error(reader.errorString().toStdString());
					}
					try
					{
						calibrationDateTime = parseStoredDateTime(dateTimeText);
					}
					catch (const std::runtime_error&)
					{
						throw std::runtime_error(
							"<DateTime> must use UTC ISO-8601 or the legacy dd-MM-yyyy HH:mm:ss format.");
					}
				}
				else if (elementName == u"Camera")
				{
					if (cameraIntrinsics)
					{
						throw std::runtime_error("Duplicate <Camera> element.");
					}
					cameraIntrinsics = CameraIntrinsics::readXml(reader);
				}
				else if (elementName == u"Resolution")
				{
					if (cameraResolution)
					{
						throw std::runtime_error("Duplicate <Resolution> element.");
					}
					const int widthMax = readIntAttribute(reader, QStringLiteral("widthMax"));
					const int heightMax = readIntAttribute(reader, QStringLiteral("heightMax"));
					const int width = readIntAttribute(reader, QStringLiteral("width"));
					const int height = readIntAttribute(reader, QStringLiteral("height"));
					const int offsetX = readIntAttribute(reader, QStringLiteral("offsetX"));
					const int offsetY = readIntAttribute(reader, QStringLiteral("offsetY"));
					requireEmptyElement(reader);
					if (widthMax <= 0 || heightMax <= 0 || width <= 0 || height <= 0 ||
						offsetX < 0 || offsetY < 0 ||
						offsetX + static_cast<std::int64_t>(width) > widthMax ||
						offsetY + static_cast<std::int64_t>(height) > heightMax)
					{
						throw std::runtime_error("Camera resolution and ROI dimensions are invalid.");
					}
					cameraResolution.emplace(widthMax, heightMax, offsetX, offsetY, width, height);
				}
				else if (elementName == u"Pose")
				{
					if (cameraPose)
					{
						throw std::runtime_error("Duplicate <Pose> element.");
					}
					if (reader.attributes().value(QStringLiteral("convention")) != QStringLiteral("cameraToWorld"))
					{
						throw std::runtime_error("<Pose> must use the cameraToWorld convention.");
					}

					CameraPose::Transform transform = CameraPose::Transform::Identity();
					int row = 0;
					while (reader.readNextStartElement())
					{
						if (reader.name() != QStringLiteral("Row") || row >= 4)
						{
							throw std::runtime_error("<Pose> must contain exactly four <Row> elements.");
						}
						const auto valuesAttribute = reader.attributes().value(QStringLiteral("values"));
					if (valuesAttribute.isNull())
						{
							throw std::runtime_error("Each <Row> requires a 'values' attribute.");
						}
						const QStringList values = valuesAttribute.toString().split(
							QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
						if (values.size() != 4)
						{
							throw std::runtime_error("Each pose row must contain four values.");
						}
						for (int column = 0; column < 4; ++column)
						{
							transform.matrix()(row, column) = readFiniteDouble(values.at(column),
								QStringLiteral("pose matrix"));
						}
						requireEmptyElement(reader);
						++row;
					}
					if (reader.hasError())
					{
						throw std::runtime_error(reader.errorString().toStdString());
					}
					if (row != 4)
					{
						throw std::runtime_error("<Pose> must contain exactly four <Row> elements.");
					}
					cameraPose.emplace(transform);
				}
				else if (elementName == u"Points")
				{
					if (targetPoints)
					{
						throw std::runtime_error("Duplicate <Points> element.");
					}
					targetPoints = readTargetPoints(reader);
				}
				else if (elementName == u"Distances")
				{
					if (targetDistances)
					{
						throw std::runtime_error("Duplicate <Distances> element.");
					}
					targetDistances = readTargetDistances(reader);
				}
				else
				{
					throw std::runtime_error(QStringLiteral("Unexpected element <%1>.")
						.arg(elementName).toStdString());
				}
			}

			if (reader.hasError())
			{
				throw std::runtime_error(reader.errorString().toStdString());
			}
			while (!reader.atEnd())
			{
				reader.readNext();
				if (reader.isStartElement())
				{
					throw std::runtime_error("Unexpected content after the root element.");
				}
			}
			if (reader.hasError())
			{
				throw std::runtime_error(reader.errorString().toStdString());
			}
			if (!calibrationName || !calibrationDateTime || !cameraIntrinsics ||
				!cameraResolution || !cameraPose)
			{
				throw std::runtime_error("Camera calibration XML is missing one or more required elements.");
			}

			CameraCalibration calibration(calibrationName->toStdString(), std::move(*cameraIntrinsics),
				std::move(*cameraPose), std::move(*cameraResolution), *calibrationDateTime,
				std::move(calibrationId));
			calibration.setCameraId(cameraId);
			calibration.setCameraUserDefinedName(cameraUserDefinedName);
			calibration.setCameraIpAddress(cameraIpAddress);
			calibration.setMatchCameraId(matchCameraId);
			if (targetPoints)
			{
				calibration.setTargetPoints(*targetPoints);
			}
			if (targetDistances)
			{
				calibration.setTargetDistances(*targetDistances);
			}
			return calibration;
		}
		catch (const std::exception& exception)
		{
			throw xmlError(fileName, QString::fromUtf8(exception.what()));
		}
	}
}
