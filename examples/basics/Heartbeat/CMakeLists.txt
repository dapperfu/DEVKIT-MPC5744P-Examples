########################################################################
# Heartbeat
#
# The CMake counterpart of this directory's Makefile. Besides src/ (found by
# cmake/devkit.cmake) the project builds the FreeRTOS kernel and MPC5744P
# port and the start-up sources of ../Hello_World_FreeRTOS, without a heap.
# Its include/ comes first, so its FreeRTOSConfig.h is the one found.
#
# Build with LLVM (default) or GCC, one build directory per toolchain:
#   cmake -B build-llvm && cmake --build build-llvm
#   cmake -B build-gcc -DTOOLCHAIN=gcc && cmake --build build-gcc
#   cmake -B build-revb -DBOARD_REV=B && cmake --build build-revb
#
# The ELF, HEX, BIN and S19 files are written to this directory. The link
# fails its post-build step when an allocator is in the image (HB-MEM-004).
# The host and SIL tests and the RAM report run from the Makefile.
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
# Reused FreeRTOS kernel, port, headers and start-up sources
########################################################################

get_filename_component(BASE_DIR "${PROJ_DIR}/../Hello_World_FreeRTOS" ABSOLUTE)
set(FREERTOS_DIR      "${BASE_DIR}/FreeRTOS")
set(FREERTOS_PORT_DIR "${FREERTOS_DIR}/portable/GCC/MPC5744P")

target_sources(${PROJ_NAME}.elf PRIVATE
    # FreeRTOS kernel and port; no heap (HB-MEM-001)
    "${FREERTOS_DIR}/tasks.c"
    "${FREERTOS_DIR}/queue.c"
    "${FREERTOS_DIR}/list.c"
    "${FREERTOS_PORT_DIR}/port.c"
    "${FREERTOS_PORT_DIR}/portasm.S"
    # Exception vectors, boot header, INTC set-up, clocks
    "${BASE_DIR}/src/Vector.c"
    "${BASE_DIR}/src/flashrchw.c"
    "${BASE_DIR}/src/MPC57xx__Interrupt_Init.c"
    "${BASE_DIR}/src/mode_entry.c"
)

target_include_directories(${PROJ_NAME}.elf PRIVATE
    "${FREERTOS_DIR}/include"
    "${FREERTOS_PORT_DIR}"
    "${BASE_DIR}/include"
)

# Board revision (HB-BRD-001)
set(BOARD_REV "E" CACHE STRING "DEVKIT-MPC5744P board revision: E or B")
if(BOARD_REV STREQUAL "B")
    target_compile_definitions(${PROJ_NAME}.elf PRIVATE BOARD_REV_B)
elseif(NOT BOARD_REV STREQUAL "E")
    message(FATAL_ERROR "BOARD_REV must be E or B, not '${BOARD_REV}'")
endif()

########################################################################
# No dynamic allocation in the image (HB-MEM-004)
########################################################################

if(TOOLCHAIN STREQUAL "gcc")
    set(NM "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}nm")
else()
    set(NM "${LLVM_TOOL_PREFIX}llvm-nm")
endif()

add_custom_command(TARGET ${PROJ_NAME}.elf POST_BUILD
    COMMAND sh -c "found=$(\"$1\" \"$2\" | awk '{ print $NF }' | grep -x -E 'malloc|calloc|realloc|free|pvPortMalloc|vPortFree' || true); if [ -n \"$found\" ]; then echo \"error: dynamic allocation linked: $found\" >&2; rm -f \"$2\"; exit 1; fi"
            sh "${NM}" $<TARGET_FILE:${PROJ_NAME}.elf>
    COMMENT "Checking that no allocator is linked"
    VERBATIM
)
