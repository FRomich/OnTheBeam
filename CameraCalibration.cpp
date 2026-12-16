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

			std::optional<QString> calibrationName;
			std::optional<DateTime> calibrationDateTime;
			std::optional<CameraIntrinsics> cameraIntrinsics;
			std::optional<CameraResolution> cameraResolution;
			std::optional<CameraPose> cameraPose;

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
			return calibration;
		}
		catch (const std::exception& exception)
		{
			throw xmlError(fileName, QString::fromUtf8(exception.what()));
		}
	}
}
