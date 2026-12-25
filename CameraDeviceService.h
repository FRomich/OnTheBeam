#pragma once

#include <CameraSdk/Camera.h>

#include <memory>
#include <string>
#include <vector>

class CameraDeviceService
{
public:
	CameraDeviceService();

	std::vector<camera_sdk::CameraDescriptor> enumerate() const;
	std::unique_ptr<camera_sdk::ICamera> open(const camera_sdk::CameraDescriptor& camera) const;

private:
	std::unique_ptr<camera_sdk::ICameraProvider> m_provider;
};
