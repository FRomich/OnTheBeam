#include "CameraIntrinsics.h"

#include <QFile>
#include <QStringList>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <array>
#include <limits>
#include <string>

namespace
{
	std::runtime_error xmlError(const QString& fileName, const QString& reason)
	{
		return std::runtime_error((QStringLiteral("Camera intrinsics XML error in '%1': %2")
			.arg(fileName, reason)).toStdString());
	}
}

namespace geometry
{
	void CameraIntrinsics::saveXml(const QString& fileName) const
	{
		QFile file(fileName);
		if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
		{
			throw xmlError(fileName, file.errorString());
		}

		QXmlStreamWriter writer(&file);
		writer.setAutoFormatting(true);
		writer.writeStartDocument();
		writer.writeStartElement(QStringLiteral("Camera"));
		writer.writeEmptyElement(QStringLiteral("InternalParameters"));
		writer.writeAttribute(QStringLiteral("AU"), QString::number(fx(), 'g', std::numeric_limits<double>::max_digits10));
		writer.writeAttribute(QStringLiteral("AV"), QString::number(fy(), 'g', std::numeric_limits<double>::max_digits10));
		writer.writeAttribute(QStringLiteral("U0"), QString::number(cx(), 'g', std::numeric_limits<double>::max_digits10));
		writer.writeAttribute(QStringLiteral("V0"), QString::number(cy(), 'g', std::numeric_limits<double>::max_digits10));
		writer.writeEmptyElement(QStringLiteral("Distortion"));
		writer.writeAttribute(QStringLiteral("K1"), QString::number(k1(), 'g', std::numeric_limits<double>::max_digits10));
		writer.writeAttribute(QStringLiteral("K2"), QString::number(k2(), 'g', std::numeric_limits<double>::max_digits10));
		writer.writeAttribute(QStringLiteral("P1"), QString::number(p1(), 'g', std::numeric_limits<double>::max_digits10));
		writer.writeAttribute(QStringLiteral("P2"), QString::number(p2(), 'g', std::numeric_limits<double>::max_digits10));
		writer.writeEndElement();
		writer.writeEndDocument();

		if (writer.hasError() || !file.flush())
		{
			throw xmlError(fileName, file.errorString().isEmpty() ? QStringLiteral("Failed to write the document.") : file.errorString());
		}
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

		std::array<double, 8> parameters{};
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
				: QStringList{QStringLiteral("K1"), QStringLiteral("K2"), QStringLiteral("P1"), QStringLiteral("P2")};
			const std::size_t offset = groupIndex == 0 ? 0 : 4;
			for (std::size_t index = 0; index < static_cast<std::size_t>(attributeNames.size()); ++index)
			{
				const QString& attributeName = attributeNames.at(static_cast<qsizetype>(index));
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
			throw xmlError(fileName, reader.errorString());
		}
		if (!found[0] || !found[1])
		{
			throw xmlError(fileName, QStringLiteral("The <Camera> element must contain both <InternalParameters> and <Distortion>."));
		}

		while (!reader.atEnd())
		{
			reader.readNext();
			if (reader.isStartElement())
			{
				throw xmlError(fileName, QStringLiteral("Unexpected content after the root element."));
			}
		}
		if (reader.hasError())
		{
			throw xmlError(fileName, reader.errorString());
		}

		return CameraIntrinsics(parameters[0], parameters[1], parameters[2], parameters[3],
			RadialDistortion(parameters[4], parameters[5], 0.0),
			TangentialDistortion(parameters[6], parameters[7]));
	}
}
