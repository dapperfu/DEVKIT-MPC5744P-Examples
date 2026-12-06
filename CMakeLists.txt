########################################################################
# DEVKIT-MPC5744P-Examples
#
# Top-level CMakeLists.txt. Builds every C example project for NXP's
# DEVKIT-MPC5744P board.
# The CMake counterpart of this directory's Makefile: adds every
# subdirectory that has a CMakeLists.txt.
#
# Build with LLVM (default) or GCC, one build directory per toolchain:
#   cmake -B build-llvm && cmake --build build-llvm
#   cmake -B build-gcc -DTOOLCHAIN=gcc && cmake --build build-gcc
# See docs/BUILDING.md for every -D option.
#
# Each project writes its ELF, HEX, BIN and S19 files to its own directory.
# One project: cmake --build <dir> --target <project>.elf
########################################################################

cmake_minimum_required(VERSION 3.15)

# Path to the repository root directory
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/." ABSOLUTE)

# Select the toolchain and set up its compilers (must come before project())
include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

project(DEVKIT-MPC5744P-Examples C ASM)

# The C examples. The Rust examples (examples/rust/) build with cargo from rust/ (see rust/README.md).
set(DEVKIT_SUBDIRS examples)

# Add each subdirectory
include("${E200MK_DIR}/cmake/devkit-subdirs.cmake")
