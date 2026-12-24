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

#include <chrono>
#include <cstdint>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
	QImage rgbFrameToImage(const std::vector<std::uint8_t>& rgb, int width, int height)
	{
		if (width <= 0 || height <= 0)
		{
			return {};
		}

		const std::size_t packedBytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3;
		if (rgb.size() < packedBytes)
		{
			return {};
		}

		QImage image(width, height, QImage::Format_RGB888);
		if (image.isNull())
		{
			return {};
		}

		const int packedStride = width * 3;
		for (int y = 0; y < height; ++y)
		{
			std::memcpy(
				image.scanLine(y),
				rgb.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(packedStride),
				static_cast<std::size_t>(packedStride));
		}
		return image;
	}
}

FrameProcessor::FrameProcessor(std::shared_ptr<FrameBuffer> frameBuffer, QString outputDirectory,
	TensorRTModel* model, std::vector<MatchPair> pairs, geometry::BoundingCylinder cylinder,
	RoMaSettings romaSettings)
	: m_frameBuffer(std::move(frameBuffer))
	, m_outputDirectory(std::move(outputDirectory))
	, m_model(model)
	, m_pairs(std::move(pairs))
	, m_cylinder(std::move(cylinder))
	, m_romaSettings(std::move(romaSettings))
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
	if (m_model != nullptr && m_model->isLoaded() && !m_pairs.empty() &&
		!m_model->prepareWorkers(static_cast<int>(m_pairs.size())))
	{
		qCritical() << "Cannot prepare RoMa inference workers.";
		return false;
	}

	m_writeClosed = false;
	m_matchStopping = false;
	try
	{
		m_writeThread = std::thread(&FrameProcessor::writeFiles, this);
		m_matchThreads.reserve(m_pairs.size());
		for (std::size_t pairIndex = 0; pairIndex < m_pairs.size(); ++pairIndex)
		{
			m_matchThreads.emplace_back(&FrameProcessor::matchPair, this, pairIndex);
		}
		m_receiveThread = std::thread(&FrameProcessor::receiveFrames, this);
	}
	catch (const std::exception& exception)
	{
		qCritical().noquote() << "Cannot start frame processor threads:" << exception.what();
		stop();
		return false;
	}

	m_started = true;
	LOG_MESSAGE(QStringLiteral("Saving camera frames to '%1'").arg(m_outputDirectory), LOG_STANDARD);
	return true;
}

void FrameProcessor::stop()
{
	if (m_frameBuffer)
	{
		m_frameBuffer->close();
	}
	if (m_receiveThread.joinable())
	{
		m_receiveThread.join();
	}

	{
		std::lock_guard lock(m_mutex);
		m_matchStopping = true;
	}
	m_matchReady.notify_all();
	for (std::thread& matcher : m_matchThreads)
	{
		if (matcher.joinable())
		{
			matcher.join();
		}
	}
	m_matchThreads.clear();

	{
		std::lock_guard lock(m_mutex);
		m_writeClosed = true;
	}
	m_writeReady.notify_all();
	if (m_writeThread.joinable())
	{
		m_writeThread.join();
	}

	m_started = false;
	m_pendingFrames.clear();
	m_pendingClouds.clear();
	m_sequenceStartedAt.clear();
	m_writeJobs.clear();
}

QString FrameProcessor::outputDirectory() const
{
	return m_outputDirectory;
}

bool FrameProcessor::usedByPair(const std::string& cameraId) const
{
	for (const MatchPair& pair : m_pairs)
	{
		if (pair.cameraId == cameraId || pair.matchCameraId == cameraId)
		{
			return true;
		}
	}
	return false;
}

void FrameProcessor::enqueueWrite(WriteJob job)
{
	{
		std::lock_guard lock(m_mutex);
		m_writeJobs.push_back(std::move(job));
	}
	m_writeReady.notify_one();
}

bool FrameProcessor::takeReadyPair(std::size_t pairIndex, std::uint64_t& sequence,
	QImage& cameraImage, QImage& matchImage)
{
	const MatchPair& pair = m_pairs[pairIndex];
	auto cameraFrames = m_pendingFrames.find(pair.cameraId);
	auto matchFrames = m_pendingFrames.find(pair.matchCameraId);
	if (cameraFrames == m_pendingFrames.end() || matchFrames == m_pendingFrames.end())
	{
		return false;
	}

	for (auto cameraImageIt = cameraFrames->second.begin(); cameraImageIt != cameraFrames->second.end(); ++cameraImageIt)
	{
		auto matchImageIt = matchFrames->second.find(cameraImageIt->first);
		if (matchImageIt == matchFrames->second.end())
		{
			continue;
		}

		sequence = cameraImageIt->first;
		cameraImage = cameraImageIt->second;
		matchImage = matchImageIt->second;
		cameraFrames->second.erase(cameraImageIt);
		matchFrames->second.erase(matchImageIt);
		return true;
	}
	return false;
}

void FrameProcessor::collectPairCloud(std::uint64_t sequence, std::size_t pairIndex,
	std::vector<roma::ColoredPoint> points)
{
	std::vector<roma::ColoredPoint> merged;
	qint64 elapsedMs = 0;
	{
		std::lock_guard lock(m_mutex);
		auto& sequenceClouds = m_pendingClouds[sequence];
		sequenceClouds[pairIndex] = std::move(points);
		if (sequenceClouds.size() != m_pairs.size())
		{
			return;
		}

		for (std::size_t index = 0; index < m_pairs.size(); ++index)
		{
			const std::vector<roma::ColoredPoint>& pairPoints = sequenceClouds[index];
			merged.insert(merged.end(), pairPoints.begin(), pairPoints.end());
		}
		m_pendingClouds.erase(sequence);

		const auto startedAt = m_sequenceStartedAt.find(sequence);
		if (startedAt != m_sequenceStartedAt.end())
		{
			elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now() - startedAt->second).count();
		}
		m_sequenceStartedAt.erase(sequence);
	}

	if (merged.empty())
	{
		return;
	}

	LOG_MESSAGE(QStringLiteral("Frame %1 cloud ready in %2 ms")
		.arg(sequence).arg(elapsedMs), LOG_STANDARD);

	WriteJob job;
	job.xyzPath = QDir(m_outputDirectory).filePath(QStringLiteral("xyz/%1.xyz").arg(sequence));
	job.points = std::move(merged);
	enqueueWrite(std::move(job));
}

void FrameProcessor::matchPair(std::size_t pairIndex)
{
	while (true)
	{
		std::uint64_t sequence = 0;
		QImage cameraImage;
		QImage matchImage;
		{
			std::unique_lock lock(m_mutex);
			m_matchReady.wait(lock, [this, pairIndex, &sequence, &cameraImage, &matchImage]
			{
				return m_matchStopping ||
					takeReadyPair(pairIndex, sequence, cameraImage, matchImage);
			});
			if (cameraImage.isNull() || matchImage.isNull())
			{
				if (!takeReadyPair(pairIndex, sequence, cameraImage, matchImage))
				{
					return;
				}
			}
		}
		if (cameraImage.isNull() || matchImage.isNull())
		{
			return;
		}

		std::vector<roma::ColoredPoint> points;
		try
		{
			if (m_model == nullptr || !m_model->isLoaded())
			{
				throw std::runtime_error("RoMa model is not loaded.");
			}

			const int inputSize = m_model->inputSize();
			if (inputSize <= 0)
			{
				throw std::runtime_error("RoMa model input size is unknown.");
			}

			RoMaProcessor::ImageTensor tensorA;
			RoMaProcessor::ImageTensor tensorB;
			if (!RoMaProcessor::prepare(cameraImage, tensorA, inputSize) ||
				!RoMaProcessor::prepare(matchImage, tensorB, inputSize))
			{
				throw std::runtime_error("Cannot prepare captured frames for RoMa.");
			}

			std::vector<std::vector<float>> outputs;
			if (!m_model->infer(static_cast<int>(pairIndex), {tensorA.data, tensorB.data}, outputs) ||
				outputs.size() < 2)
			{
				throw std::runtime_error("RoMa inference failed.");
			}

			RoMaMatcher::Options matchOptions;
			matchOptions.modelSize = inputSize;
			matchOptions.maxMatches = m_romaSettings.maxMatches;
			matchOptions.minOverlap = m_romaSettings.minOverlap;
			const std::vector<roma::Match2D> matches = RoMaMatcher::extract(
				outputs[0], outputs[1],
				tensorA.width, tensorA.height,
				tensorB.width, tensorB.height,
				matchOptions);
			points = roma::buildCloud(
				m_pairs[pairIndex].calibration, m_pairs[pairIndex].matchCalibration,
				matches, cameraImage, m_cylinder);
		}
		catch (const std::exception& exception)
		{
			qWarning().noquote() << "Cannot match frame" << sequence
				<< "for pair" << pairIndex << ":" << exception.what();
		}

		collectPairCloud(sequence, pairIndex, std::move(points));
	}
}

void FrameProcessor::writeFiles()
{
	std::unordered_set<QString> createdDirectories;
	std::uint64_t savedFrameCount = 0;
	bool writeErrorLogged = false;

	while (true)
	{
		WriteJob job;
		{
			std::unique_lock lock(m_mutex);
			m_writeReady.wait(lock, [this] { return m_writeClosed || !m_writeJobs.empty(); });
			if (m_writeJobs.empty())
			{
				break;
			}
			job = std::move(m_writeJobs.front());
			m_writeJobs.pop_front();
		}

		if (!job.xyzPath.isEmpty())
		{
			try
			{
				roma::saveXyz(job.xyzPath, job.points);
				LOG_MESSAGE(QStringLiteral("Saved %1 XYZ points for frame %2")
					.arg(job.points.size()).arg(QFileInfo(job.xyzPath).completeBaseName()), LOG_STANDARD);
			}
			catch (const std::exception& exception)
			{
				qWarning().noquote() << "Cannot save merged XYZ:" << exception.what();
			}
			continue;
		}

		const QString cameraDirectory = QFileInfo(job.bmpPath).absolutePath();
		if (!createdDirectories.contains(cameraDirectory))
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
			createdDirectories.insert(cameraDirectory);
		}

		QFile bmpFile(job.bmpPath);
		if (!bmpFile.open(QIODevice::WriteOnly) ||
			bmpFile.write(job.bmpData) != job.bmpData.size() ||
			!bmpFile.flush())
		{
			if (!writeErrorLogged)
			{
				qCritical().noquote() << "Cannot save BMP camera frame:" << job.bmpPath << bmpFile.errorString();
				writeErrorLogged = true;
			}
			continue;
		}

		QFile metadataFile(job.metadataPath);
		if (!metadataFile.open(QIODevice::WriteOnly | QIODevice::Text))
		{
			if (!writeErrorLogged)
			{
				qCritical().noquote() << "Cannot save camera frame metadata:" << job.metadataPath
					<< metadataFile.errorString();
				writeErrorLogged = true;
			}
			continue;
		}

		QTextStream metadata(&metadataFile);
		metadata << job.metadata;
		metadata.flush();
		if (metadata.status() != QTextStream::Ok || !metadataFile.flush())
		{
			if (!writeErrorLogged)
			{
				qCritical().noquote() << "Cannot flush camera frame metadata:" << job.metadataPath
					<< metadataFile.errorString();
				writeErrorLogged = true;
			}
			continue;
		}

		++savedFrameCount;
		if (savedFrameCount == 1)
		{
			LOG_MESSAGE(QStringLiteral("First frame saved: %1").arg(job.bmpPath), LOG_STANDARD);
		}
	}

	LOG_MESSAGE(QStringLiteral("Frame processor stopped; saved %1 frame(s)").arg(savedFrameCount), LOG_STANDARD);
}

void FrameProcessor::receiveFrames()
{
	const QString sessionId = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
	const QRegularExpression invalidFileNameCharacters(QStringLiteral("[^A-Za-z0-9._-]"));
	std::unordered_map<std::string, std::uint64_t> frameCounters;
	bool convertErrorLogged = false;
	BufferedFrame bufferedFrame;

	while (m_frameBuffer->waitPop(bufferedFrame))
	{
		QString cameraDirectoryName = QString::fromStdString(bufferedFrame.cameraId)
			.replace(invalidFileNameCharacters, QStringLiteral("_"));
		if (cameraDirectoryName.isEmpty())
		{
			cameraDirectoryName = QStringLiteral("camera");
		}

		const std::uint64_t sequence = frameCounters[bufferedFrame.cameraId]++;
		const QString cameraDirectory = QDir(m_outputDirectory).filePath(cameraDirectoryName);
		const QString fileStem = QStringLiteral("%1_%2_%3")
			.arg(sessionId)
			.arg(bufferedFrame.frame.frameNumber)
			.arg(sequence);
		if (bufferedFrame.camera == nullptr)
		{
			if (!convertErrorLogged)
			{
				qCritical() << "Cannot convert camera frame: camera handle is unavailable.";
				convertErrorLogged = true;
			}
			continue;
		}

		if (usedByPair(bufferedFrame.cameraId))
		{
			try
			{
				const std::vector<std::uint8_t> rgb = bufferedFrame.camera->convertFrameToRgb(bufferedFrame.frame);
				QImage image = rgbFrameToImage(
					rgb,
					static_cast<int>(bufferedFrame.frame.width),
					static_cast<int>(bufferedFrame.frame.height));
				if (image.isNull())
				{
					throw std::runtime_error("Cannot build RGB image from converted camera frame.");
				}

				{
					std::lock_guard lock(m_mutex);
					const auto startedAt = m_sequenceStartedAt.find(sequence);
					if (startedAt == m_sequenceStartedAt.end() ||
						bufferedFrame.receivedAt < startedAt->second)
					{
						m_sequenceStartedAt[sequence] = bufferedFrame.receivedAt;
					}
					m_pendingFrames[bufferedFrame.cameraId][sequence] = std::move(image);
				}
				m_matchReady.notify_all();
			}
			catch (const std::exception& exception)
			{
				if (!convertErrorLogged)
				{
					qCritical().noquote() << "Cannot convert camera frame to RGB:"
						<< QString::fromUtf8(exception.what());
					convertErrorLogged = true;
				}
			}
		}

		std::vector<std::uint8_t> bmpData;
		try
		{
			bmpData = bufferedFrame.camera->saveFrameAsBmp(bufferedFrame.frame);
		}
		catch (const std::exception& exception)
		{
			if (!convertErrorLogged)
			{
				qCritical().noquote() << "Cannot convert camera frame to BMP:"
					<< QString::fromUtf8(exception.what());
				convertErrorLogged = true;
			}
			continue;
		}

		WriteJob job;
		job.bmpPath = QDir(cameraDirectory).filePath(fileStem + QStringLiteral(".bmp"));
		job.metadataPath = QDir(cameraDirectory).filePath(fileStem + QStringLiteral(".txt"));
		job.bmpData = QByteArray(reinterpret_cast<const char*>(bmpData.data()),
			static_cast<int>(bmpData.size()));
		job.metadata = QStringLiteral(
			"cameraId=%1\nwidth=%2\nheight=%3\npixelFormat=%4\nframeNumber=%5\n"
			"hostTimestamp=%6\ndeviceTimestamp=%7\ndataBytes=%8\nbmpFile=%9\n")
			.arg(QString::fromStdString(bufferedFrame.cameraId))
			.arg(bufferedFrame.frame.width)
			.arg(bufferedFrame.frame.height)
			.arg(bufferedFrame.frame.pixelFormat)
			.arg(bufferedFrame.frame.frameNumber)
			.arg(bufferedFrame.frame.hostTimestamp)
			.arg(bufferedFrame.frame.deviceTimestamp)
			.arg(bufferedFrame.frame.data.size())
			.arg(QFileInfo(job.bmpPath).fileName());
		enqueueWrite(std::move(job));
	}
}
