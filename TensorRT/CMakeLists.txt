
cmake_minimum_required(VERSION 3.25)

set(TENSORRT_ROOT "${CMAKE_CURRENT_LIST_DIR}")

# CUDA Toolkit
find_package(CUDAToolkit 13.5 EXACT REQUIRED)

# TensorRT
find_package(TensorRT-Enterprise 11.5 CONFIG REQUIRED
    COMPONENTS core plugins onnxparser
    PATHS "${TENSORRT_ROOT}/cmake"
    NO_DEFAULT_PATH
)

# Main TensorRT target
add_library(TensorRT INTERFACE)

target_link_libraries(TensorRT INTERFACE
    TRT::tensorrt
    TRT::tensorrt_plugins
    TRT::tensorrt_vc_plugins
    TRT::nvonnxparser
	CUDA::cudart
)

message(STATUS "TensorRT version: ${TensorRT_VERSION}")
message(STATUS "TensorRT CUDA: ${TensorRT_CUDA_VERSION}")
message(STATUS "CUDA Toolkit: ${CUDAToolkit_VERSION}")
