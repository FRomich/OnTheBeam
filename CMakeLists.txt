cmake_minimum_required(VERSION 3.21)

project(CameraCalibration VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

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
find_package(Qt6 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

qt_add_executable(${PROJECT_NAME} WIN32
)

target_sources(${PROJECT_NAME}
    PRIVATE
        main.cpp
        MainWindow.cpp
        CameraCalibrationDialog.cpp
        CameraCalibration.cpp
        CameraSelectionDialog.cpp
        CameraIntrinsics.cpp
        PlanarPoseEstimator.cpp
        StereoCameraPoseEstimator.cpp
        Settings.cpp
        MainWindow.ui
        CameraCalibrationDialog.ui
        CameraSelectionDialog.ui
    PUBLIC
        MainWindow.h
        CameraCalibrationDialog.h
        CameraSelectionDialog.h
        PlanarPoseEstimator.h
        StereoCameraPoseEstimator.h
        Settings.h
        CameraCalibration.h
        CameraIntrinsics.h
        CameraPose.h
        CameraResolution.h
        Point2D.h
        Point3D.h
        Plane3D.h
        Ray3D.h
        Geometry.h
)


source_group("include" REGULAR_EXPRESSION ".*\\.h$")
source_group("src" REGULAR_EXPRESSION ".*\\.cpp$")
source_group("ui" REGULAR_EXPRESSION ".*\\.ui$")

target_link_libraries(${PROJECT_NAME}
	PRIVATE
		Qt6::Widgets
        Eigen3::Eigen
)

target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        $<INSTALL_INTERFACE:include>
)
