if(NOT BUILD_DIR OR NOT OUTPUT_DIR OR NOT SOURCE_DIR)
	message(FATAL_ERROR "BUILD_DIR, OUTPUT_DIR and SOURCE_DIR are required")
endif()

file(MAKE_DIRECTORY "${OUTPUT_DIR}")
file(MAKE_DIRECTORY "${OUTPUT_DIR}/engine/onnx")
file(MAKE_DIRECTORY "${OUTPUT_DIR}/engine/trt")

file(GLOB runtime_files
	"${BUILD_DIR}/*.exe"
	"${BUILD_DIR}/*.dll"
)
file(COPY ${runtime_files} DESTINATION "${OUTPUT_DIR}")

foreach(plugin_dir IN ITEMS platforms styles imageformats iconengines tls generic networkinformation)
	if(EXISTS "${BUILD_DIR}/${plugin_dir}")
		file(COPY "${BUILD_DIR}/${plugin_dir}" DESTINATION "${OUTPUT_DIR}")
	endif()
endforeach()

file(GLOB mvs_files
	"${MVS_RUNTIME}/*.dll"
	"${MVS_RUNTIME}/*.cti"
	"${MVS_RUNTIME}/*.ax"
	"${MVS_RUNTIME}/*.ini"
)
if(mvs_files)
	file(COPY ${mvs_files} DESTINATION "${OUTPUT_DIR}")
endif()

set(cuda_dir "${CUDA_BIN}/x64")
if(NOT EXISTS "${cuda_dir}")
	set(cuda_dir "${CUDA_BIN}")
endif()
file(GLOB cuda_dlls "${cuda_dir}/*.dll")
if(cuda_dlls)
	file(COPY ${cuda_dlls} DESTINATION "${OUTPUT_DIR}")
endif()

if(CRT_LIBS)
	file(COPY ${CRT_LIBS} DESTINATION "${OUTPUT_DIR}")
endif()

foreach(mode IN ITEMS turbo fast base precise)
	set(onnx_file "${SOURCE_DIR}/engine/onnx/romav2_${mode}_ref_trt.onnx")
	if(EXISTS "${onnx_file}")
		file(COPY "${onnx_file}" DESTINATION "${OUTPUT_DIR}/engine/onnx")
	endif()

	set(engine_file "${SOURCE_DIR}/engine/trt/romav2_${mode}_ref.engine")
	if(EXISTS "${engine_file}")
		file(COPY "${engine_file}" DESTINATION "${OUTPUT_DIR}/engine/trt")
	endif()
endforeach()
