#include "CameraCalibration.h"

#include <QDateTime>
#include <QSaveFile>
#include <QStringList>
#include <QXmlStreamWriter>

#include <chrono>
#include <limits>
#include <stdexcept>

namespace
{
	std::runtime_error xmlError(const QString& fileName, const QString& reason)
	{
		return std::runtime_error((QStringLiteral("Camera calibration XML error in '%1': %2")
			.arg(fileName, reason)).toStdString());
	}
}

namespace geometry
{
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
		writer.writeTextElement(QStringLiteral("Name"), QString::fromStdString(name()));

		const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
			calibrationDateTime().time_since_epoch()).count();
		writer.writeTextElement(QStringLiteral("DateTime"),
			QDateTime::fromSecsSinceEpoch(timestamp, Qt::UTC).toString(Qt::ISODate));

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
}
