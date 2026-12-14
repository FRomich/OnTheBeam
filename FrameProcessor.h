#pragma once

#include "FrameBuffer.h"

#include <QString>

#include <memory>
#include <thread>

class FrameProcessor final
{
public:
	FrameProcessor(std::shared_ptr<FrameBuffer> frameBuffer, QString outputDirectory);
	~FrameProcessor();

	FrameProcessor(const FrameProcessor&) = delete;
	FrameProcessor& operator=(const FrameProcessor&) = delete;

	bool start();
	void stop();
	QString outputDirectory() const;

private:
	void processFrames();

	std::shared_ptr<FrameBuffer> m_frameBuffer;
	QString m_outputDirectory;
	std::thread m_worker;
	bool m_started = false;
};
