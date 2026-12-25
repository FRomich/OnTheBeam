#include "CameraSdk/Camera.h"

#include <MvCameraControl.h>

#include <algorithm>
#include <cassert>
#include <exception>
#include <iomanip>
#include <limits>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace camera_sdk
{
	namespace
	{
		std::string sdkError(const char* operation, int result)
		{
			std::ostringstream message;
			message << "MVS " << operation << " failed (0x"
				<< std::hex << std::uppercase << static_cast<unsigned int>(result) << ").";
			return message.str();
		}

		template<std::size_t Size>
		std::string readString(const unsigned char (&buffer)[Size])
		{
			const auto* end = std::find(buffer, buffer + Size, static_cast<unsigned char>(0));
			return std::string(reinterpret_cast<const char*>(buffer),
				static_cast<std::size_t>(end - buffer));
		}

		std::string gigeAddress(unsigned int address)
		{
			std::ostringstream value;
			value << ((address >> 24) & 0xff) << '.'
				<< ((address >> 16) & 0xff) << '.'
				<< ((address >> 8) & 0xff) << '.'
				<< (address & 0xff);
			return value.str();
		}

		class MvsCamera final : public ICamera
		{
		public:
			explicit MvsCamera(const MV_CC_DEVICE_INFO& deviceInfo)
			{
				const int createResult = MV_CC_CreateHandle(&m_handle, &deviceInfo);
				if (createResult != MV_OK)
				{
					throw std::runtime_error(sdkError("MV_CC_CreateHandle", createResult));
				}

				const int openResult = MV_CC_OpenDevice(m_handle);
				if (openResult != MV_OK)
				{
					MV_CC_DestroyHandle(m_handle);
					m_handle = nullptr;
					throw std::runtime_error(sdkError("MV_CC_OpenDevice", openResult));
				}
				m_isOpen = true;
				try
				{
					readStreamSettings();
				}
				catch (...)
				{
					release();
					throw;
				}
			}

			~MvsCamera() override
			{
				release();
			}

			void startGrabbing(FrameCallback frameCallback,
				CameraErrorCallback errorCallback) override
			{
				if (!m_isOpen)
				{
					throw std::logic_error("Cannot start grabbing: camera is closed.");
				}
				if (m_isGrabbing)
				{
					throw std::logic_error("Camera is already grabbing.");
				}
				if (!frameCallback)
				{
					throw std::invalid_argument("A frame callback is required to start grabbing.");
				}

				{
					std::lock_guard lock(m_callbackMutex);
					m_frameCallback = std::move(frameCallback);
					m_errorCallback = std::move(errorCallback);
				}

				int result = MV_CC_RegisterImageCallBackEx(
					m_handle, &MvsCamera::onFrame, this);
				if (result != MV_OK)
				{
					clearCallbacks();
					throw std::runtime_error(sdkError("MV_CC_RegisterImageCallBackEx", result));
				}

				result = MV_CC_StartGrabbing(m_handle);
				if (result != MV_OK)
				{
					clearCallbacks();
					throw std::runtime_error(sdkError("MV_CC_StartGrabbing", result));
				}
				m_isGrabbing = true;
			}

			void stopGrabbing() override
			{
				if (!m_isGrabbing)
				{
					return;
				}

				const int result = MV_CC_StopGrabbing(m_handle);
				if (result != MV_OK)
				{
					throw std::runtime_error(sdkError("MV_CC_StopGrabbing", result));
				}

				m_isGrabbing = false;
				clearCallbacks();
			}

			std::vector<std::uint8_t> convertFrameToRgb(const ImageFrame& frame) override
			{
				if (!m_isOpen || m_handle == nullptr)
				{
					throw std::logic_error("Cannot convert a frame: camera is closed.");
				}
				if (frame.data.empty() || frame.width == 0 || frame.height == 0 ||
					frame.data.size() > std::numeric_limits<unsigned int>::max())
				{
					throw std::invalid_argument("Camera frame data or dimensions are invalid for RGB conversion.");
				}

				const std::uint64_t pixelCount = static_cast<std::uint64_t>(frame.width) * frame.height;
				if (pixelCount > std::numeric_limits<unsigned int>::max() / 3)
				{
					throw std::length_error("Converted RGB image is too large.");
				}
				const std::size_t rgbBytes = static_cast<std::size_t>(pixelCount * 3);
				std::vector<std::uint8_t> rgb(rgbBytes);

				if (frame.pixelFormat == static_cast<std::uint32_t>(PixelType_Gvsp_RGB8_Packed))
				{
					if (frame.data.size() < rgbBytes)
					{
						throw std::invalid_argument("RGB8 frame buffer is smaller than width * height * 3.");
					}
					std::copy_n(frame.data.data(), rgbBytes, rgb.begin());
					return rgb;
				}

				if (frame.pixelFormat == static_cast<std::uint32_t>(PixelType_Gvsp_BGR8_Packed))
				{
					if (frame.data.size() < rgbBytes)
					{
						throw std::invalid_argument("BGR8 frame buffer is smaller than width * height * 3.");
					}
					for (std::size_t index = 0; index < rgbBytes; index += 3)
					{
						rgb[index] = frame.data[index + 2];
						rgb[index + 1] = frame.data[index + 1];
						rgb[index + 2] = frame.data[index];
					}
					return rgb;
				}

				MV_CC_PIXEL_CONVERT_PARAM_EX convertParameters{};
				convertParameters.nWidth = frame.width;
				convertParameters.nHeight = frame.height;
				convertParameters.enSrcPixelType = static_cast<MvGvspPixelType>(frame.pixelFormat);
				convertParameters.pSrcData = const_cast<unsigned char*>(frame.data.data());
				convertParameters.nSrcDataLen = static_cast<unsigned int>(frame.data.size());
				convertParameters.enDstPixelType = PixelType_Gvsp_RGB8_Packed;
				convertParameters.pDstBuffer = rgb.data();
				convertParameters.nDstBufferSize = static_cast<unsigned int>(rgb.size());

				const int result = MV_CC_ConvertPixelTypeEx(m_handle, &convertParameters);
				if (result != MV_OK)
				{
					throw std::runtime_error(sdkError("MV_CC_ConvertPixelTypeEx", result));
				}
				if (convertParameters.nDstLen != 0 && convertParameters.nDstLen < rgb.size())
				{
					throw std::runtime_error("MVS SDK returned an incomplete RGB conversion.");
				}
				return rgb;
			}

			std::vector<std::uint8_t> saveFrameAsBmp(const ImageFrame& frame) override
			{
				if (!m_isOpen || m_handle == nullptr)
				{
					throw std::logic_error("Cannot convert a frame: camera is closed.");
				}
				if (frame.data.empty() || frame.width == 0 || frame.height == 0 ||
					frame.data.size() > std::numeric_limits<unsigned int>::max())
				{
					throw std::invalid_argument("Camera frame data or dimensions are invalid for BMP conversion.");
				}

				constexpr std::uint64_t bufferOverhead = 1024 * 1024;
				const std::uint64_t pixelCount = static_cast<std::uint64_t>(frame.width) * frame.height;
				const std::uint64_t maximumBufferSize = std::numeric_limits<unsigned int>::max();
				if (pixelCount > (maximumBufferSize - bufferOverhead) / 4)
				{
					throw std::length_error("Converted BMP is too large for the MVS SDK buffer.");
				}
				const std::uint64_t outputCapacity = pixelCount * 4 + bufferOverhead;

				std::vector<std::uint8_t> bmpData(static_cast<std::size_t>(outputCapacity));
				MV_SAVE_IMAGE_PARAM_EX3 saveParameters{};
				saveParameters.pData = const_cast<unsigned char*>(frame.data.data());
				saveParameters.nDataLen = static_cast<unsigned int>(frame.data.size());
				saveParameters.enPixelType = static_cast<MvGvspPixelType>(frame.pixelFormat);
				saveParameters.nWidth = frame.width;
				saveParameters.nHeight = frame.height;
				saveParameters.pImageBuffer = bmpData.data();
				saveParameters.nBufferSize = static_cast<unsigned int>(bmpData.size());
				saveParameters.enImageType = MV_Image_Bmp;
				saveParameters.iMethodValue = 1;

				const int result = MV_CC_SaveImageEx3(m_handle, &saveParameters);
				if (result != MV_OK)
				{
					throw std::runtime_error(sdkError("MV_CC_SaveImageEx3", result));
				}
				if (saveParameters.nImageLen == 0 || saveParameters.nImageLen > bmpData.size())
				{
					throw std::runtime_error("MVS SDK returned an invalid BMP image length.");
				}
				bmpData.resize(saveParameters.nImageLen);
				return bmpData;
			}

			void close() override
			{
				const char* failedOperation = nullptr;
				const int result = release(&failedOperation);
				if (result != MV_OK)
				{
					throw std::runtime_error(sdkError(failedOperation, result));
				}
			}

			bool isOpen() const noexcept override { return m_isOpen; }
			bool isGrabbing() const noexcept override { return m_isGrabbing; }

			CameraStreamSettings streamSettings() const override
			{
				if (!m_isOpen)
				{
					throw std::logic_error("Cannot read stream settings: camera is closed.");
				}
				return m_streamSettings;
			}

		private:
			static std::uint32_t pixelBitCount(std::uint32_t pixelFormat) noexcept
			{
				return (pixelFormat >> 16) & 0xffu;
			}

			void readIntegerFeature(const char* name, std::uint32_t& value)
			{
				MVCC_INTVALUE_EX feature{};
				const int result = MV_CC_GetIntValueEx(m_handle, name, &feature);
				if (result != MV_OK)
				{
					throw std::runtime_error(sdkError(name, result));
				}
				if (feature.nCurValue < 0 ||
					feature.nCurValue > static_cast<int64_t>(std::numeric_limits<std::uint32_t>::max()))
				{
					throw std::runtime_error(std::string("MVS feature ") + name + " is out of range.");
				}
				value = static_cast<std::uint32_t>(feature.nCurValue);
			}

			void readStreamSettings()
			{
				readIntegerFeature("Width", m_streamSettings.width);
				readIntegerFeature("Height", m_streamSettings.height);
				readIntegerFeature("OffsetX", m_streamSettings.offsetX);
				readIntegerFeature("OffsetY", m_streamSettings.offsetY);

				MVCC_ENUMVALUE pixelFormat{};
				const int result = MV_CC_GetEnumValue(m_handle, "PixelFormat", &pixelFormat);
				if (result != MV_OK)
				{
					throw std::runtime_error(sdkError("PixelFormat", result));
				}
				m_streamSettings.pixelFormat = pixelFormat.nCurValue;
			}

			static void __stdcall onFrame(unsigned char* data, MV_FRAME_OUT_INFO_EX* frameInfo, void* userData) noexcept
			{
				auto* camera = static_cast<MvsCamera*>(userData);
				if (camera == nullptr || data == nullptr || frameInfo == nullptr)
				{
					return;
				}

				try
				{
					ImageFrame frame;
					const std::uint64_t frameLength = frameInfo->nFrameLenEx != 0
						? frameInfo->nFrameLenEx
						: frameInfo->nFrameLen;
					if (frameLength > frame.data.max_size())
					{
						throw std::length_error("MVS frame is too large to fit in memory.");
					}
					frame.width = frameInfo->nExtendWidth != 0 ? frameInfo->nExtendWidth : frameInfo->nWidth;
					frame.height = frameInfo->nExtendHeight != 0 ? frameInfo->nExtendHeight : frameInfo->nHeight;
					frame.pixelFormat = static_cast<std::uint32_t>(frameInfo->enPixelType);
					const std::uint32_t bitCount = pixelBitCount(frame.pixelFormat);
					if (bitCount > 0 && (bitCount % 8u) == 0u)
					{
						const std::uint64_t expectedLength =
							static_cast<std::uint64_t>(frame.width) * frame.height * (bitCount / 8u);
						assert(frameLength == expectedLength);
					}
					else
					{
						assert(frameLength > 0);
					}
					frame.data.resize(static_cast<std::size_t>(frameLength));
					std::copy_n(data, frame.data.size(), frame.data.begin());
					frame.frameNumber = frameInfo->nFrameNum;
					frame.hostTimestamp = frameInfo->nHostTimeStamp;
					frame.deviceTimestamp = (static_cast<std::uint64_t>(frameInfo->nDevTimeStampHigh) << 32) |
						frameInfo->nDevTimeStampLow;

					FrameCallback callback;
					{
						std::lock_guard lock(camera->m_callbackMutex);
						callback = camera->m_frameCallback;
					}
					if (callback)
					{
						callback(std::move(frame));
					}
				}
				catch (const std::exception& exception)
				{
					camera->reportCallbackError(exception.what());
				}
				catch (...)
				{
					camera->reportCallbackError("Unknown exception while handling an MVS image callback.");
				}
			}

			void reportCallbackError(const std::string& message) noexcept
			{
				try
				{
					CameraErrorCallback callback;
					{
						std::lock_guard lock(m_callbackMutex);
						callback = m_errorCallback;
					}
					if (callback)
					{
						callback(message);
					}
				}
				catch (...)
				{
				}
			}

			void clearCallbacks() noexcept
			{
				std::lock_guard lock(m_callbackMutex);
				m_frameCallback = {};
				m_errorCallback = {};
			}

			int release(const char** failedOperation = nullptr) noexcept
			{
				int firstError = MV_OK;
				const char* firstFailedOperation = nullptr;
				if (m_handle != nullptr)
				{
					if (m_isGrabbing)
					{
						const int result = MV_CC_StopGrabbing(m_handle);
						if (result != MV_OK && firstError == MV_OK)
						{
							firstError = result;
							firstFailedOperation = "MV_CC_StopGrabbing";
						}
						m_isGrabbing = false;
					}
					if (m_isOpen)
					{
						const int result = MV_CC_CloseDevice(m_handle);
						if (result != MV_OK && firstError == MV_OK)
						{
							firstError = result;
							firstFailedOperation = "MV_CC_CloseDevice";
						}
						m_isOpen = false;
					}
					const int result = MV_CC_DestroyHandle(m_handle);
					if (result != MV_OK && firstError == MV_OK)
					{
						firstError = result;
						firstFailedOperation = "MV_CC_DestroyHandle";
					}
					m_handle = nullptr;
				}
				clearCallbacks();
				if (failedOperation != nullptr)
				{
					*failedOperation = firstFailedOperation;
				}
				return firstError;
			}

			void* m_handle = nullptr;
			bool m_isOpen = false;
			bool m_isGrabbing = false;
			CameraStreamSettings m_streamSettings;
			std::mutex m_callbackMutex;
			FrameCallback m_frameCallback;
			CameraErrorCallback m_errorCallback;
		};
	}

	class MvsCameraProvider final : public ICameraProvider
	{
	public:
		std::vector<CameraDescriptor> enumerate() override
		{
			MV_CC_DEVICE_INFO_LIST devices{};
			const int result = MV_CC_EnumDevices(MV_GIGE_DEVICE, &devices);
			if (result != MV_OK)
			{
				throw std::runtime_error(sdkError("MV_CC_EnumDevices", result));
			}

			std::vector<CameraDescriptor> cameras;
			cameras.reserve(devices.nDeviceNum);
			for (unsigned int index = 0; index < devices.nDeviceNum; ++index)
			{
				const MV_CC_DEVICE_INFO* device = devices.pDeviceInfo[index];
				if (device == nullptr)
				{
					continue;
				}

				CameraDescriptor descriptor;
				std::string identity;
				if (device->nTLayerType != MV_GIGE_DEVICE)
				{
					continue;
				}

				const auto& info = device->SpecialInfo.stGigEInfo;
				descriptor.userDefinedName = readString(info.chUserDefinedName);
				descriptor.ipAddress = gigeAddress(info.nCurrentIp);
				const std::string serialNumber = readString(info.chSerialNumber);
				identity = serialNumber.empty() ? gigeAddress(info.nCurrentIp) : serialNumber;

				descriptor.id = "mvs:" + std::to_string(device->nTLayerType) + ":" + identity;
				descriptor.backendData = std::make_shared<MV_CC_DEVICE_INFO>(*device);
				cameras.push_back(std::move(descriptor));
			}
			return cameras;
		}

		std::unique_ptr<ICamera> open(const CameraDescriptor& camera) override
		{
			if (!camera.backendData)
			{
				throw std::invalid_argument("Camera descriptor was not created by this MVS provider.");
			}

			const auto deviceInfo = std::static_pointer_cast<const MV_CC_DEVICE_INFO>(camera.backendData);
			return std::make_unique<MvsCamera>(*deviceInfo);
		}
	};

	std::unique_ptr<ICameraProvider> makeMvsCameraProvider()
	{
		return std::make_unique<MvsCameraProvider>();
	}
}
