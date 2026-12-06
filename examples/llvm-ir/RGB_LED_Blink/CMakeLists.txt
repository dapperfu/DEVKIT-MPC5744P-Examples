########################################################################
# RGB_LED_Blink
#
# The three colours of the RGB LED blink, written in LLVM IR. The CMake
# counterpart of this directory's Makefile. See description.txt.
#
# The program is src/rgb_led_blink.ll, compiled by clang into an object
# file that is linked with the shared startup code. There is no C code in
# this project.
#
# Only the LLVM toolchain builds the IR. With -DTOOLCHAIN=gcc the project is
# skipped.
#
# Build with LLVM (default):
#   cmake -B build-llvm && cmake --build build-llvm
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

# The IR is built by clang only: skipped with any other toolchain
if(NOT TOOLCHAIN STREQUAL "llvm")
    message(STATUS "${PROJ_NAME} is written in LLVM IR and is built with TOOLCHAIN=llvm only: skipped")
    return()
endif()

# Include the main build rules
include("${E200MK_DIR}/cmake/devkit.cmake")

########################################################################
# LLVM IR
########################################################################

# The IR program, and its object file (next to the source, as for a C file)
set(LL_SRC "${PROJ_DIR}/src/rgb_led_blink.ll")
set(LL_OBJ "${PROJ_DIR}/src/rgb_led_blink.o")

# Compile the IR with clang, for the same target and machine options as C
add_custom_command(
    OUTPUT "${LL_OBJ}"
    COMMAND ${CMAKE_C_COMPILER} --target=${LLVM_TARGET} ${MACH_FLAGS} -c "${LL_SRC}" -o "${LL_OBJ}"
    DEPENDS "${LL_SRC}"
    COMMENT "Compiling ${LL_SRC}"
    VERBATIM
)

# The IR object is linked with the startup code and the other objects
target_sources(${PROJ_NAME}.elf PRIVATE "${LL_OBJ}")
