cmake_minimum_required(VERSION 3.21)

project(CameraSdk VERSION 1.0.0 LANGUAGES CXX)

if(NOT WIN32)
	message(FATAL_ERROR "CameraSdk currently supports Windows only because its available backend is Hikvision MVS.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
	message(FATAL_ERROR "The configured MVS SDK library is 64-bit; build CameraSdk for x64.")
endif()

set(MVS_ROOT "C:/Program Files (x86)/MVS/Development" CACHE PATH "Hikvision MVS development SDK root")
set(MVS_RUNTIME "C:/Program Files (x86)/Common Files/MVS/Runtime/Win64_x64" CACHE PATH "Hikvision MVS runtime directory")
set(MVS_INCLUDE_DIR "${MVS_ROOT}/Includes")
set(MVS_LIBRARY "${MVS_ROOT}/Libraries/win64/MvCameraControl.lib")

if(NOT EXISTS "${MVS_INCLUDE_DIR}/MvCameraControl.h")
	message(FATAL_ERROR "MVS SDK headers not found. Set MVS_ROOT to the MVS Development directory.")
endif()
if(NOT EXISTS "${MVS_LIBRARY}")
	message(FATAL_ERROR "MVS import library not found: ${MVS_LIBRARY}")
endif()

add_library(CameraSdk SHARED
	include/CameraSdk/Camera.h
	src/MvsCameraProvider.cpp
)

add_library(CameraSdk::CameraSdk ALIAS CameraSdk)

target_compile_features(CameraSdk PUBLIC cxx_std_20)
target_compile_definitions(CameraSdk PRIVATE CAMERA_SDK_BUILD)
target_include_directories(CameraSdk
	PUBLIC
		$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
		$<INSTALL_INTERFACE:include>
	PRIVATE
		"${MVS_INCLUDE_DIR}"
)
target_link_libraries(CameraSdk PRIVATE "${MVS_LIBRARY}")

if(TARGET OnTheBeam)
	set(_camera_sdk_runtime_dir "$<TARGET_FILE_DIR:OnTheBeam>")
else()
	set(_camera_sdk_runtime_dir "${CMAKE_CURRENT_BINARY_DIR}/bin")
endif()

set_target_properties(CameraSdk PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${_camera_sdk_runtime_dir}"
	LIBRARY_OUTPUT_DIRECTORY "${_camera_sdk_runtime_dir}"
	ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib"
)

foreach(MVS_DLL IN ITEMS
	MvCameraControl.dll
	MVGigEVisionSDK.dll
	MediaProcess.dll
	MvUsb3vTL.dll
)
	if(NOT EXISTS "${MVS_RUNTIME}/${MVS_DLL}")
		message(FATAL_ERROR "Required MVS runtime DLL not found: ${MVS_RUNTIME}/${MVS_DLL}")
	endif()
	add_custom_command(TARGET CameraSdk POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${MVS_RUNTIME}/${MVS_DLL}"
			"$<TARGET_FILE_DIR:CameraSdk>"
		VERBATIM
	)
endforeach()
