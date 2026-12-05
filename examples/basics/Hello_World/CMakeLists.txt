########################################################################
# Project CMakeLists.txt Template
#
# This is a minimal CMakeLists.txt for projects using the DEVKIT-MPC5744P-Examples
# build system, the CMake counterpart of this directory's Makefile. It configures
# the target MCU and includes the shared CMake modules in ${E200MK_DIR}/cmake.
#
# Required Variables:
#   MCU         - Target microcontroller (e.g., MPC5744P)
#   E200MK_DIR  - Path to the repository root directory (relative to this file)
#
# Build with GCC (default) or LLVM, one build directory per toolchain:
#   cmake -B build-gcc && cmake --build build-gcc
#   cmake -B build-llvm -DTOOLCHAIN=llvm -DLLVM_TOOLCHAIN_DIR=/path/to/llvm
#   cmake --build build-llvm
# Give the toolchain as -D options: CMake keeps them for the re-configure it
# runs during cmake --build, but not environment variables.
#
# The ELF, HEX, BIN and S19 files are written to this directory.
########################################################################

cmake_minimum_required(VERSION 3.15)

# Target microcontroller model
set(MCU "MPC5744P")

# Path to the repository root directory
# Adjust this path based on your project's location relative to the repository root
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

# Select the toolchain and set up its compilers (must come before project())
include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

# The project, and its output files, are named after this directory
get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)

# Include the main build rules
include("${E200MK_DIR}/cmake/devkit.cmake")
