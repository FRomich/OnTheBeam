#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"
#include "FrameBuffer.h"
#include "RoMaCloud.h"
#include "Settings.h"

#include <QByteArray>
#include <QImage>
#include <QString>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class TensorRTModel;

class FrameProcessor final
{
public:
	struct StereoPair
	{
		std::string leftCameraId;
		std::string rightCameraId;
		geometry::CameraCalibration leftCalibration;
		geometry::CameraCalibration rightCalibration;
	};

	FrameProcessor(std::shared_ptr<FrameBuffer> frameBuffer, QString outputDirectory,
		TensorRTModel* model, std::vector<StereoPair> pairs,
		geometry::BoundingCylinder cylinder, RoMaSettings romaSettings);
	~FrameProcessor();

	FrameProcessor(const FrameProcessor&) = delete;
	FrameProcessor& operator=(const FrameProcessor&) = delete;

	bool start();
	void stop();
	QString outputDirectory() const;

private:
	struct WriteJob
	{
		QString bmpPath;
		QString metadataPath;
		QByteArray bmpData;
		QString metadata;
		QString xyzPath;
		std::vector<roma::ColoredPoint> points;
	};

	void receiveFrames();
	void writeFiles();
	void matchPair(std::size_t pairIndex);
	bool takeReadyPair(std::size_t pairIndex, std::uint64_t& sequence,
		QImage& leftImage, QImage& rightImage);
	void collectPairCloud(std::uint64_t sequence, std::size_t pairIndex,
		std::vector<roma::ColoredPoint> points);
	void enqueueWrite(WriteJob job);
	bool usedByPair(const std::string& cameraId) const;

	std::shared_ptr<FrameBuffer> m_frameBuffer;
	QString m_outputDirectory;
	TensorRTModel* m_model = nullptr;
	std::vector<StereoPair> m_pairs;
	geometry::BoundingCylinder m_cylinder;
	RoMaSettings m_romaSettings;
	std::map<std::string, std::map<std::uint64_t, QImage>> m_pendingFrames;
	std::map<std::uint64_t, std::map<std::size_t, std::vector<roma::ColoredPoint>>> m_pendingClouds;
	std::map<std::uint64_t, std::chrono::steady_clock::time_point> m_sequenceStartedAt;
	std::deque<WriteJob> m_writeJobs;
	std::mutex m_mutex;
	std::condition_variable m_matchReady;
	std::condition_variable m_writeReady;
	std::thread m_receiveThread;
	std::thread m_writeThread;
	std::vector<std::thread> m_matchThreads;
	bool m_started = false;
	bool m_writeClosed = false;
	bool m_matchStopping = false;
};
