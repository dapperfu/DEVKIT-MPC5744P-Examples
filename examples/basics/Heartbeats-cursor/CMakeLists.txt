########################################################################
# Heartbeats-cursor
#
# CMake counterpart of this directory's Makefile. src/ is picked up by
# cmake/devkit.cmake.
#
#   cmake -B build-llvm && cmake --build build-llvm
#   cmake -B build-gcc -DTOOLCHAIN=gcc && cmake --build build-gcc
########################################################################

cmake_minimum_required(VERSION 3.15)

set(MCU "MPC5744P")

get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)

include("${E200MK_DIR}/cmake/devkit.cmake")
