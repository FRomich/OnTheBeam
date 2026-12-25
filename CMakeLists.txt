cmake_minimum_required(VERSION 3.21)

project(OnTheBeam VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

list( APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake/" )

include( DeployQt )

#Eigen
include(FetchContent)

FetchContent_Declare(
    Eigen
    GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
    GIT_TAG        5.0.1
    GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(Eigen)

#QT
find_package(Qt6 REQUIRED COMPONENTS Widgets OpenGL)
qt_standard_project_setup()
set(CMAKE_AUTORCC ON)

qt_add_executable(${PROJECT_NAME} WIN32
)

add_subdirectory(CameraSdk)
add_subdirectory(TensorRT)

target_sources(${PROJECT_NAME}
    PRIVATE
        main.cpp
        MainWindow.cpp
        MessageLog.cpp
        FileLogSink.cpp
        FrameProcessor.cpp
        CameraDeviceService.cpp
        CaptureSession.cpp
        CameraManager.cpp
        CameraWidget.cpp
        AddCameraDialog.cpp
        CameraImageCanvas.cpp
        CameraImageLoader.cpp
        CameraImageView.cpp
        CameraProjection.cpp
        StereoTriangulator.cpp
        CameraCalibrationDialog.cpp
        View3DPoseDialog.cpp
        BoundingCylinderCalibrationDialog.cpp
        CameraCalibration.cpp
        CameraSelectionDialog.cpp
        CameraIntrinsics.cpp
        PlanarPoseEstimator.cpp
        StereoCameraPoseEstimator.cpp
        Settings.cpp
        RoMaProcessor.cpp
        RoMaMatcher.cpp
        RoMaCloud.cpp
        EngineLayout.cpp
        NeuroEngineConfigurationDialog.cpp
        MainWindow.ui
        CameraWidget.ui
        AddCameraDialog.ui
        CameraCalibrationDialog.ui
        CameraSelectionDialog.ui
        View3DPoseDialog.ui
        res/markers.qrc
        BoundingCylinderCalibrationDialog.ui
        NeuroEngineConfigurationDialog.ui
        TensorRTModel.cpp

    PUBLIC
        MainWindow.h
        MessageLog.h
        LogSink.h
        FileLogSink.h
        FrameBuffer.h
        FrameProcessor.h
        CameraDeviceService.h
        CaptureSession.h
        CameraManager.h
        CameraWidget.h
        AddCameraDialog.h
        CameraImageCanvas.h
        CameraImageLoader.h
        CameraImageView.h
        CameraProjection.h
        StereoTriangulator.h
        CameraCalibrationDialog.h
        View3DPoseDialog.h
        BoundingCylinderCalibrationDialog.h
        CameraSelectionDialog.h
        PlanarPoseEstimator.h
        StereoCameraPoseEstimator.h
        Settings.h
        CameraCalibration.h
        CameraIntrinsics.h
        CameraPose.h
        CameraResolution.h
        Point2D.h
        BoundingCylinder.h
        Point3D.h
        Plane3D.h
        Ray3D.h
        Geometry.h
        TensorRTModel.h
        RoMaProcessor.h
        RoMaMatcher.h
        RoMaCloud.h
        EngineLayout.h
        NeuroEngineConfigurationDialog.h
)


source_group("include" REGULAR_EXPRESSION ".*\\.h$")
source_group("src" REGULAR_EXPRESSION ".*\\.cpp$")
source_group("ui" REGULAR_EXPRESSION ".*\\.ui$")
source_group("rsc" REGULAR_EXPRESSION ".*\\.qrc$")

target_link_libraries(${PROJECT_NAME}
	PRIVATE
		Qt6::Widgets
		Qt6::OpenGL
		Eigen3::Eigen
		CameraSdk
		TensorRT
)

target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        $<INSTALL_INTERFACE:include>
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_target_properties(${PROJECT_NAME} PROPERTIES
        BUILD_RPATH "$ORIGIN"
        INSTALL_RPATH "$ORIGIN"
    )
endif()

DeployQt(
	TARGET
		${PROJECT_NAME}
	DEPLOY_PATH
		${PROJECT_NAME}
)

set(TENSORRT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/TensorRT")
if(WIN32)
    add_custom_command(TARGET OnTheBeam POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${TENSORRT_ROOT}/bin"
            "$<TARGET_FILE_DIR:OnTheBeam>"
        COMMENT "Copying TensorRT DLLs"
    )
endif()

include(OnTheBeamRelease)