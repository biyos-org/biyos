include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)

run(0 version)
if(NOT out STREQUAL "${VERSION}\n")
    message(FATAL_ERROR "version printed '${out}', the package is ${VERSION}")
endif()
