cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS "../esplay-sdk/")
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esplay-smsplusgx)

add_custom_target(appfs_image ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin
            ${CMAKE_BINARY_DIR}/${CMAKE_PROJECT_NAME}.emu
    DEPENDS gen_${CMAKE_PROJECT_NAME}_binary
    VERBATIM)
