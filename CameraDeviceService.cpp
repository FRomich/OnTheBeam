#include "CameraDeviceService.h"

CameraDeviceService::CameraDeviceService()
	: m_provider(camera_sdk::makeMvsCameraProvider())
{
}

std::vector<camera_sdk::CameraDescriptor> CameraDeviceService::enumerate() const
{
	return m_provider->enumerate();
}

std::unique_ptr<camera_sdk::ICamera> CameraDeviceService::open(
	const camera_sdk::CameraDescriptor& camera) const
{
	return m_provider->open(camera);
}
