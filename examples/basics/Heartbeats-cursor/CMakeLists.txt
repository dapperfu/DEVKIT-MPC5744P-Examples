########################################################################
# Heartbeats-cursor
#
# CMake counterpart of this directory's Makefile. FreeRTOS is linked
# without a heap implementation.
########################################################################

cmake_minimum_required(VERSION 3.15)

set(MCU "MPC5744P")

get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)

include("${E200MK_DIR}/cmake/devkit.cmake")

set(FREERTOS_DIR "${PROJ_DIR}/FreeRTOS")
set(FREERTOS_PORT_DIR "${FREERTOS_DIR}/portable/GCC/MPC5744P")

target_sources(${PROJ_NAME}.elf PRIVATE
    "${FREERTOS_DIR}/tasks.c"
    "${FREERTOS_DIR}/queue.c"
    "${FREERTOS_DIR}/list.c"
    "${FREERTOS_PORT_DIR}/port.c"
    "${FREERTOS_PORT_DIR}/portasm.S"
)

target_include_directories(${PROJ_NAME}.elf PRIVATE
    "${FREERTOS_DIR}/include"
    "${FREERTOS_PORT_DIR}"
)
