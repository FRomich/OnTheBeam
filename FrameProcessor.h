#pragma once

#include "BoundingCylinder.h"
#include "CameraCalibration.h"
#include "FrameBuffer.h"

#include <QString>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <QImage>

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
		geometry::BoundingCylinder cylinder);
	~FrameProcessor();

	FrameProcessor(const FrameProcessor&) = delete;
	FrameProcessor& operator=(const FrameProcessor&) = delete;

	bool start();
	void stop();
	QString outputDirectory() const;

private:
	void processFrames();
	void matchReadyPairs(const std::string& cameraId, std::uint64_t sequence);
	void dropOldFrames(const std::string& cameraId, std::uint64_t sequence);

	std::shared_ptr<FrameBuffer> m_frameBuffer;
	QString m_outputDirectory;
	TensorRTModel* m_model = nullptr;
	std::vector<StereoPair> m_pairs;
	geometry::BoundingCylinder m_cylinder;
	std::map<std::string, std::map<std::uint64_t, QImage>> m_pendingFrames;
	std::thread m_worker;
	bool m_started = false;
};
