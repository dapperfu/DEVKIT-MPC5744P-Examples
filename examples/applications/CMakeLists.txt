########################################################################
# Examples: applications
#
# Larger programs: FreeRTOS, XCP on CAN and the benchmark.
# The CMake counterpart of this directory's Makefile: adds every
# subdirectory that has a CMakeLists.txt.
#
# Build with GCC (default) or LLVM, one build directory per toolchain:
#   cmake -B build-gcc && cmake --build build-gcc
#   cmake -B build-llvm -DTOOLCHAIN=llvm -DLLVM_TOOLCHAIN_DIR=/path/to/llvm
#   cmake --build build-llvm
# See docs/BUILDING.md for every -D option.
#
# Each project writes its ELF, HEX, BIN and S19 files to its own directory.
# One project: cmake --build <dir> --target <project>.elf
########################################################################

cmake_minimum_required(VERSION 3.15)

# Path to the repository root directory
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# Select the toolchain and set up its compilers (must come before project())
include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

project(DEVKIT-MPC5744P-examples-applications C ASM)

# Add each subdirectory
include("${E200MK_DIR}/cmake/devkit-subdirs.cmake")
