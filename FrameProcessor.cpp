#include "FrameProcessor.h"

#include "MessageLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>

#include <cstdint>
#include <exception>
#include <unordered_map>
#include <unordered_set>
#include <utility>

FrameProcessor::FrameProcessor(std::shared_ptr<FrameBuffer> frameBuffer, QString outputDirectory)
	: m_frameBuffer(std::move(frameBuffer))
	, m_outputDirectory(std::move(outputDirectory))
{
}

FrameProcessor::~FrameProcessor()
{
	stop();
}

bool FrameProcessor::start()
{
	if (m_started)
	{
		return true;
	}
	if (!m_frameBuffer)
	{
		qCritical() << "Cannot start frame processor without a frame buffer.";
		return false;
	}
	if (!QDir().mkpath(m_outputDirectory))
	{
		qCritical().noquote() << "Cannot create frame output directory:" << m_outputDirectory;
		return false;
	}

	try
	{
		m_worker = std::thread(&FrameProcessor::processFrames, this);
	}
	catch (const std::exception& exception)
	{
		qCritical().noquote() << "Cannot start frame processor thread:" << exception.what();
		return false;
	}
	m_started = true;
	LOG_MESSAGE(QStringLiteral("Saving camera frames to '%1'").arg(m_outputDirectory), LOG_STANDARD);
	return true;
}

void FrameProcessor::stop()
{
	if (!m_started)
	{
		return;
	}

	m_frameBuffer->close();
	if (m_worker.joinable())
	{
		m_worker.join();
	}
	m_started = false;
}

QString FrameProcessor::outputDirectory() const
{
	return m_outputDirectory;
}

void FrameProcessor::processFrames()
{
	const QString sessionId = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
	const QRegularExpression invalidFileNameCharacters(QStringLiteral("[^A-Za-z0-9._-]"));
	std::unordered_map<std::string, std::uint64_t> frameCounters;
	std::unordered_set<QString> createdCameraDirectories;
	std::uint64_t savedFrameCount = 0;
	bool writeErrorLogged = false;
	BufferedFrame bufferedFrame;

	while (m_frameBuffer->waitPop(bufferedFrame))
	{
		QString cameraDirectoryName = QString::fromStdString(bufferedFrame.cameraId)
			.replace(invalidFileNameCharacters, QStringLiteral("_"));
		if (cameraDirectoryName.isEmpty())
		{
			cameraDirectoryName = QStringLiteral("camera");
		}

		const QString cameraDirectory = QDir(m_outputDirectory).filePath(cameraDirectoryName);
		if (!createdCameraDirectories.contains(cameraDirectory))
		{
			if (!QDir().mkpath(cameraDirectory))
			{
				if (!writeErrorLogged)
				{
					qCritical().noquote() << "Cannot create camera frame directory:" << cameraDirectory;
					writeErrorLogged = true;
				}
				continue;
			}
			createdCameraDirectories.insert(cameraDirectory);
		}

		const std::uint64_t sequence = frameCounters[bufferedFrame.cameraId]++;
		const QString fileStem = QStringLiteral("%1_%2_%3")
			.arg(sessionId)
			.arg(bufferedFrame.frame.frameNumber)
			.arg(sequence);
		if (bufferedFrame.camera == nullptr)
		{
			if (!writeErrorLogged)
			{
				qCritical() << "Cannot convert camera frame: camera handle is unavailable.";
				writeErrorLogged = true;
			}
			continue;
		}

		std::vector<std::uint8_t> bmpData;
		try
		{
			bmpData = bufferedFrame.camera->saveFrameAsBmp(bufferedFrame.frame);
		}
		catch (const std::exception& exception)
		{
			if (!writeErrorLogged)
			{
				qCritical().noquote() << "Cannot convert camera frame to BMP:"
					<< QString::fromUtf8(exception.what());
				writeErrorLogged = true;
			}
			continue;
		}

		const QString bmpPath = QDir(cameraDirectory).filePath(fileStem + QStringLiteral(".bmp"));
		QFile bmpFile(bmpPath);
		if (!bmpFile.open(QIODevice::WriteOnly) ||
			bmpFile.write(reinterpret_cast<const char*>(bmpData.data()),
				static_cast<qint64>(bmpData.size())) != static_cast<qint64>(bmpData.size()) ||
			!bmpFile.flush())
		{
			if (!writeErrorLogged)
			{
				qCritical().noquote() << "Cannot save BMP camera frame:" << bmpPath << bmpFile.errorString();
				writeErrorLogged = true;
			}
			continue;
		}

		const QString metadataPath = QDir(cameraDirectory).filePath(fileStem + QStringLiteral(".txt"));
		QFile metadataFile(metadataPath);
		if (!metadataFile.open(QIODevice::WriteOnly | QIODevice::Text))
		{
			if (!writeErrorLogged)
			{
				qCritical().noquote() << "Cannot save camera frame metadata:" << metadataPath
					<< metadataFile.errorString();
				writeErrorLogged = true;
			}
			continue;
		}

		QTextStream metadata(&metadataFile);
		metadata << "cameraId=" << QString::fromStdString(bufferedFrame.cameraId) << Qt::endl
			<< "width=" << bufferedFrame.frame.width << Qt::endl
			<< "height=" << bufferedFrame.frame.height << Qt::endl
			<< "pixelFormat=" << bufferedFrame.frame.pixelFormat << Qt::endl
			<< "frameNumber=" << bufferedFrame.frame.frameNumber << Qt::endl
			<< "hostTimestamp=" << bufferedFrame.frame.hostTimestamp << Qt::endl
			<< "deviceTimestamp=" << bufferedFrame.frame.deviceTimestamp << Qt::endl
			<< "dataBytes=" << bufferedFrame.frame.data.size() << Qt::endl
			<< "bmpFile=" << QFileInfo(bmpPath).fileName() << Qt::endl;
		metadata.flush();
		if (metadata.status() != QTextStream::Ok || !metadataFile.flush())
		{
			if (!writeErrorLogged)
			{
				qCritical().noquote() << "Cannot flush camera frame metadata:" << metadataPath
					<< metadataFile.errorString();
				writeErrorLogged = true;
			}
			continue;
		}

		++savedFrameCount;
		if (savedFrameCount == 1)
		{
			LOG_MESSAGE(QStringLiteral("First frame saved: %1").arg(bmpPath), LOG_STANDARD);
		}
	}

	LOG_MESSAGE(QStringLiteral("Frame processor stopped; saved %1 frame(s)").arg(savedFrameCount), LOG_STANDARD);
}
