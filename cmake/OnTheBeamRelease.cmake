if(NOT WIN32)
	return()
endif()

set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
include(InstallRequiredSystemLibraries)

add_custom_target(OnTheBeam_release
	DEPENDS OnTheBeam
	COMMAND ${CMAKE_COMMAND}
		"-DBUILD_DIR=$<TARGET_FILE_DIR:OnTheBeam>"
		"-DOUTPUT_DIR=${CMAKE_SOURCE_DIR}/OnTheBeam_Release"
		"-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
		"-DMVS_RUNTIME=${MVS_RUNTIME}"
		"-DCUDA_BIN=${CUDAToolkit_BIN_DIR}"
		"-DCRT_LIBS=${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}"
		-P "${CMAKE_CURRENT_LIST_DIR}/PackageOnTheBeamRelease.cmake"
	COMMENT "Packaging OnTheBeam release"
	VERBATIM
)
