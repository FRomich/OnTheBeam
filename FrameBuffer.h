#pragma once

#include <CameraSdk/Camera.h>

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <string>
#include <utility>

struct BufferedFrame
{
	std::string cameraId;
	camera_sdk::ImageFrame frame;
	camera_sdk::ICamera* camera = nullptr;
	std::chrono::steady_clock::time_point receivedAt{};
};

class FrameBuffer final
{
public:
	static constexpr std::size_t Capacity = 256;

	bool push(BufferedFrame frame)
	{
		{
			std::lock_guard lock(m_mutex);
			if (m_closed || m_frames.size() >= Capacity)
			{
				return false;
			}
			frame.receivedAt = std::chrono::steady_clock::now();
			m_frames.push_back(std::move(frame));
		}
		m_condition.notify_one();
		return true;
	}

	bool waitPop(BufferedFrame& frame)
	{
		std::unique_lock lock(m_mutex);
		m_condition.wait(lock, [this] { return m_closed || !m_frames.empty(); });
		if (m_frames.empty())
		{
			return false;
		}
		frame = std::move(m_frames.front());
		m_frames.pop_front();
		return true;
	}

	void close()
	{
		{
			std::lock_guard lock(m_mutex);
			m_closed = true;
		}
		m_condition.notify_all();
	}

private:
	std::mutex m_mutex;
	std::condition_variable m_condition;
	std::deque<BufferedFrame> m_frames;
	bool m_closed = false;
};
