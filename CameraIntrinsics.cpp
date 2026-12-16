#include "CameraIntrinsics.h"

#include <QFile>
#include <QSaveFile>
#include <QStringList>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <array>
#include <charconv>
#include <string>
#include <system_error>

namespace
{
	std::runtime_error xmlError(const QString& fileName, const QString& reason)
	{
		return std::runtime_error((QStringLiteral("Camera intrinsics XML error in '%1': %2")
			.arg(fileName, reason)).toStdString());
	}

	QString formatXmlDouble(double value)
	{
		std::array<char, 768> buffer{};
		const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(),
			value, std::chars_format::fixed);
		if (result.ec != std::errc{})
		{
			throw std::runtime_error("Failed to format a camera parameter for XML.");
		}
		return QString::fromLatin1(buffer.data(), static_cast<qsizetype>(result.ptr - buffer.data()));
	}
}

namespace geometry
{
	void CameraIntrinsics::saveXml(const QString& fileName) const
	{
		QSaveFile file(fileName);
		if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
		{
			throw xmlError(fileName, file.errorString());
		}

		QXmlStreamWriter writer(&file);
		writer.setAutoFormatting(true);
		writer.writeStartDocument();
		writer.writeStartElement(QStringLiteral("Camera"));
		writeXml(writer);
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

	void CameraIntrinsics::writeXml(QXmlStreamWriter& writer) const
	{
		writer.writeEmptyElement(QStringLiteral("InternalParameters"));
		writer.writeAttribute(QStringLiteral("AU"), formatXmlDouble(fx()));
		writer.writeAttribute(QStringLiteral("AV"), formatXmlDouble(fy()));
		writer.writeAttribute(QStringLiteral("U0"), formatXmlDouble(cx()));
		writer.writeAttribute(QStringLiteral("V0"), formatXmlDouble(cy()));
		writer.writeEmptyElement(QStringLiteral("Distortion"));
		writer.writeAttribute(QStringLiteral("K1"), formatXmlDouble(k1()));
		writer.writeAttribute(QStringLiteral("K2"), formatXmlDouble(k2()));
		writer.writeAttribute(QStringLiteral("K3"), formatXmlDouble(k3()));
		writer.writeAttribute(QStringLiteral("P1"), formatXmlDouble(p1()));
		writer.writeAttribute(QStringLiteral("P2"), formatXmlDouble(p2()));
	}

	CameraIntrinsics CameraIntrinsics::loadXml(const QString& fileName)
	{
		QFile file(fileName);
		if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
		{
			throw xmlError(fileName, file.errorString());
		}

		QXmlStreamReader reader(&file);
		if (!reader.readNextStartElement() || reader.name() != QStringLiteral("Camera"))
		{
			throw xmlError(fileName, QStringLiteral("Expected a <Camera> root element."));
		}

		try
		{
			CameraIntrinsics intrinsics = readXml(reader);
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
			return intrinsics;
		}
		catch (const std::exception& exception)
		{
			throw xmlError(fileName, QString::fromUtf8(exception.what()));
		}
	}

	CameraIntrinsics CameraIntrinsics::readXml(QXmlStreamReader& reader)
	{
		if (!reader.isStartElement() || reader.name() != QStringLiteral("Camera"))
		{
			throw std::runtime_error("Expected a <Camera> element.");
		}

		std::array<double, 9> parameters{};
		std::array<bool, 2> found{};
		while (reader.readNextStartElement())
		{
			const QStringView elementName = reader.name();
			const std::size_t groupIndex = elementName == u"InternalParameters" ? 0 :
				elementName == u"Distortion" ? 1 : found.size();
			if (groupIndex == found.size())
			{
				reader.raiseError(QStringLiteral("Unexpected element <%1>.").arg(elementName));
				break;
			}
			if (found[groupIndex])
			{
				reader.raiseError(QStringLiteral("Duplicate element <%1>.").arg(elementName));
				break;
			}

			const QStringList attributeNames = groupIndex == 0
				? QStringList{QStringLiteral("AU"), QStringLiteral("AV"), QStringLiteral("U0"), QStringLiteral("V0")}
				: QStringList{QStringLiteral("K1"), QStringLiteral("K2"), QStringLiteral("K3"),
					QStringLiteral("P1"), QStringLiteral("P2")};
			const std::size_t offset = groupIndex == 0 ? 0 : 4;
			for (std::size_t index = 0; index < static_cast<std::size_t>(attributeNames.size()); ++index)
			{
				const QString& attributeName = attributeNames.at(static_cast<qsizetype>(index));
				if (groupIndex == 1 && index == 2 && !reader.attributes().hasAttribute(attributeName))
				{
					continue;
				}
				const auto attribute = reader.attributes().value(attributeName);
				bool ok = false;
				const double value = attribute.toDouble(&ok);
				if (!reader.attributes().hasAttribute(attributeName) || !ok || !std::isfinite(value))
				{
					reader.raiseError(QStringLiteral("Element <%1> requires a finite '%2' attribute.")
						.arg(elementName, attributeName));
					break;
				}
				parameters[offset + index] = value;
			}
			if (reader.hasError())
			{
				break;
			}
			const QString elementText = reader.readElementText(QXmlStreamReader::ErrorOnUnexpectedElement).trimmed();
			if (reader.hasError())
			{
				break;
			}
			if (!elementText.isEmpty())
			{
				reader.raiseError(QStringLiteral("Element <%1> must be empty.").arg(elementName));
				break;
			}
			found[groupIndex] = true;
		}

		if (reader.hasError())
		{
			throw std::runtime_error(reader.errorString().toStdString());
		}
		if (!found[0] || !found[1])
		{
			throw std::runtime_error("The <Camera> element must contain both <InternalParameters> and <Distortion>.");
		}

		return CameraIntrinsics(parameters[0], parameters[1], parameters[2], parameters[3],
			RadialDistortion(parameters[4], parameters[5], parameters[6]),
			TangentialDistortion(parameters[7], parameters[8]));
	}
}
