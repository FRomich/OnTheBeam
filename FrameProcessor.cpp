#include "FrameProcessor.h"

#include "MessageLog.h"
#include "RoMaCloud.h"
#include "RoMaMatcher.h"
#include "RoMaProcessor.h"
#include "TensorRTModel.h"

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

FrameProcessor::FrameProcessor(std::shared_ptr<FrameBuffer> frameBuffer, QString outputDirectory,
	TensorRTModel* model, std::vector<StereoPair> pairs, geometry::BoundingCylinder cylinder)
	: m_frameBuffer(std::move(frameBuffer))
	, m_outputDirectory(std::move(outputDirectory))
	, m_model(model)
	, m_pairs(std::move(pairs))
	, m_cylinder(std::move(cylinder))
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
	if (!QDir().mkpath(m_outputDirectory) ||
		!QDir().mkpath(QDir(m_outputDirectory).filePath(QStringLiteral("xyz"))))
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
	m_pendingFrames.clear();
}

QString FrameProcessor::outputDirectory() const
{
	return m_outputDirectory;
}

void FrameProcessor::dropOldFrames(const std::string& cameraId, std::uint64_t sequence)
{
	auto cameraFrames = m_pendingFrames.find(cameraId);
	if (cameraFrames == m_pendingFrames.end())
	{
		return;
	}

	constexpr std::uint64_t keepCount = 16;
	auto& frames = cameraFrames->second;
	while (!frames.empty() && frames.begin()->first + keepCount < sequence)
	{
		frames.erase(frames.begin());
	}
}

void FrameProcessor::matchReadyPairs(const std::string& cameraId, std::uint64_t sequence)
{
	if (m_model == nullptr || !m_model->isLoaded())
	{
		return;
	}

	for (std::size_t pairIndex = 0; pairIndex < m_pairs.size(); ++pairIndex)
	{
		const StereoPair& pair = m_pairs[pairIndex];
		if (pair.leftCameraId != cameraId && pair.rightCameraId != cameraId)
		{
			continue;
		}

		auto leftFrames = m_pendingFrames.find(pair.leftCameraId);
		auto rightFrames = m_pendingFrames.find(pair.rightCameraId);
		if (leftFrames == m_pendingFrames.end() || rightFrames == m_pendingFrames.end())
		{
			continue;
		}

		auto leftImage = leftFrames->second.find(sequence);
		auto rightImage = rightFrames->second.find(sequence);
		if (leftImage == leftFrames->second.end() || rightImage == rightFrames->second.end())
		{
			continue;
		}

		try
		{
			RoMaProcessor::ImageTensor tensorA;
			RoMaProcessor::ImageTensor tensorB;
			if (!RoMaProcessor::prepare(leftImage->second, tensorA) ||
				!RoMaProcessor::prepare(rightImage->second, tensorB))
			{
				throw std::runtime_error("Cannot prepare captured frames for RoMa.");
			}

			std::vector<std::vector<float>> outputs;
			if (!m_model->infer({tensorA.data, tensorB.data}, outputs) || outputs.size() < 2)
			{
				throw std::runtime_error("RoMa inference failed.");
			}

			const std::vector<roma::Match2D> matches = RoMaMatcher::extract(
				outputs[0], outputs[1],
				tensorA.width, tensorA.height,
				tensorB.width, tensorB.height);
			const std::vector<roma::ColoredPoint> points = roma::buildCloud(
				pair.leftCalibration, pair.rightCalibration, matches, leftImage->second, m_cylinder);
			const QString xyzPath = QDir(m_outputDirectory).filePath(
				QStringLiteral("xyz/pair%1_%2.xyz").arg(pairIndex).arg(sequence));
			roma::saveXyz(xyzPath, points);
			LOG_MESSAGE(QStringLiteral("Saved %1 XYZ points for pair %2 frame %3")
				.arg(points.size()).arg(pairIndex).arg(sequence), LOG_STANDARD);
		}
		catch (const std::exception& exception)
		{
			qWarning().noquote() << "Cannot match frame" << sequence
				<< "for pair" << pairIndex << ":" << exception.what();
		}

		leftFrames->second.erase(sequence);
		rightFrames->second.erase(sequence);
	}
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

		QImage image;
		if (image.loadFromData(bmpData.data(), static_cast<int>(bmpData.size()), "BMP"))
		{
			m_pendingFrames[bufferedFrame.cameraId][sequence] = std::move(image);
			dropOldFrames(bufferedFrame.cameraId, sequence);
			matchReadyPairs(bufferedFrame.cameraId, sequence);
		}

		++savedFrameCount;
		if (savedFrameCount == 1)
		{
			LOG_MESSAGE(QStringLiteral("First frame saved: %1").arg(bmpPath), LOG_STANDARD);
		}
	}

	LOG_MESSAGE(QStringLiteral("Frame processor stopped; saved %1 frame(s)").arg(savedFrameCount), LOG_STANDARD);
}
