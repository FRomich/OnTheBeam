#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#if defined(_WIN32)
#if defined(CAMERA_SDK_BUILD)
#define CAMERA_SDK_API __declspec(dllexport)
#else
#define CAMERA_SDK_API __declspec(dllimport)
#endif
#else
#define CAMERA_SDK_API
#endif

namespace camera_sdk
{
	struct CameraDescriptor
	{
		std::string id;
		std::string userDefinedName;
		std::string ipAddress;

	private:
		std::shared_ptr<const void> backendData;
		friend class MvsCameraProvider;
	};

	struct ImageFrame
	{
		std::vector<std::uint8_t> data;
		std::uint32_t width = 0;
		std::uint32_t height = 0;
		// Raw pixel-format code reported by the active backend.
		std::uint32_t pixelFormat = 0;
		std::uint32_t frameNumber = 0;
		std::int64_t hostTimestamp = 0;
		std::uint64_t deviceTimestamp = 0;
	};

	struct CameraStreamSettings
	{
		std::uint32_t width = 0;
		std::uint32_t height = 0;
		std::uint32_t offsetX = 0;
		std::uint32_t offsetY = 0;
		std::uint32_t pixelFormat = 0;
	};

	// Frame callbacks run on a backend-owned thread. ImageFrame owns its pixel data.
	using FrameCallback = std::function<void(ImageFrame)>;
	using CameraErrorCallback = std::function<void(const std::string&)>;

	class ICamera
	{
	public:
		virtual ~ICamera() = default;

		virtual void startGrabbing(FrameCallback frameCallback,
			CameraErrorCallback errorCallback = {}) = 0;
		virtual void stopGrabbing() = 0;
		// Packed RGB888, row-major, width * height * 3 bytes.
		virtual std::vector<std::uint8_t> convertFrameToRgb(const ImageFrame& frame) = 0;
		virtual std::vector<std::uint8_t> saveFrameAsBmp(const ImageFrame& frame) = 0;
		virtual void close() = 0;
		virtual bool isOpen() const noexcept = 0;
		virtual bool isGrabbing() const noexcept = 0;
		virtual CameraStreamSettings streamSettings() const = 0;
	};

	class ICameraProvider
	{
	public:
		virtual ~ICameraProvider() = default;

		virtual std::vector<CameraDescriptor> enumerate() = 0;
		virtual std::unique_ptr<ICamera> open(const CameraDescriptor& camera) = 0;
	};

	CAMERA_SDK_API std::unique_ptr<ICameraProvider> makeMvsCameraProvider();
}
