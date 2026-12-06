########################################################################
# Hello_World_FreeRTOS
#
# The CMake counterpart of this directory's Makefile. Besides src/ (found by
# cmake/devkit.cmake) the project builds the FreeRTOS kernel in FreeRTOS/
# with its MPC5744P port.
#
# Build with LLVM (default) or GCC, one build directory per toolchain:
#   cmake -B build-llvm && cmake --build build-llvm
#   cmake -B build-gcc -DTOOLCHAIN=gcc && cmake --build build-gcc
# Give the toolchain as -D options: CMake keeps them for the re-configure it
# runs during cmake --build, but not environment variables.
#
# The ELF, HEX, BIN and S19 files are written to this directory.
########################################################################

cmake_minimum_required(VERSION 3.15)

# Target microcontroller model
set(MCU "MPC5744P")

# Path to the repository root directory
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

# Select the toolchain and set up its compilers (must come before project())
include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

# The project, and its output files, are named after this directory
get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)

# Include the main build rules
include("${E200MK_DIR}/cmake/devkit.cmake")

########################################################################
# FreeRTOS
########################################################################

set(FREERTOS_DIR      "${PROJ_DIR}/FreeRTOS")
set(FREERTOS_PORT_DIR "${FREERTOS_DIR}/portable/GCC/MPC5744P")

target_sources(${PROJ_NAME}.elf PRIVATE
    # FreeRTOS kernel, heap and port
    "${FREERTOS_DIR}/tasks.c"
    "${FREERTOS_DIR}/queue.c"
    "${FREERTOS_DIR}/list.c"
    "${FREERTOS_DIR}/portable/MemMang/heap_4.c"
    "${FREERTOS_PORT_DIR}/port.c"
    "${FREERTOS_PORT_DIR}/portasm.S"
)

target_include_directories(${PROJ_NAME}.elf PRIVATE
    "${FREERTOS_DIR}/include"
    "${FREERTOS_PORT_DIR}"
)
