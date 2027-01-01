########################################################################
# FreeRTOS_HIL_Demo_MPC5744P
#
# The CMake counterpart of this directory's Makefile. src/ is found by
# cmake/devkit.cmake; the rest is in firmware/. The FreeRTOS kernel, the XCP
# server and the start-up code are those of ../FreeRTOS_XCP_MPC5744P.
#
# Build with LLVM (default) or GCC, one build directory per toolchain:
#   cmake -B build-llvm && cmake --build build-llvm
#   cmake -B build-gcc -DTOOLCHAIN=gcc && cmake --build build-gcc
# Give the toolchain as -D options: CMake keeps them for the re-configure it
# runs during cmake --build, but not environment variables.
#
# The ELF, HEX, BIN and S19 files are written to this directory.
#
#   cmake --build <dir> --target a2l
# also writes the A2L file of the XCP variables. It needs xcp-a2l from
# xcp-tooling on PATH, or -DXCP_A2L=/path/to/xcp-a2l when configuring.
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
# Firmware, FreeRTOS and the XCP server
########################################################################

set(FW           "${PROJ_DIR}/firmware")
get_filename_component(BASE_DIR "${PROJ_DIR}/../FreeRTOS_XCP_MPC5744P" ABSOLUTE)
set(FREERTOS_DIR "${BASE_DIR}/FreeRTOS")

file(GLOB FW_SOURCES "${FW}/application/*.c" "${FW}/xcp/*.c" "${FW}/drivers/*/*.c")
file(GLOB DRIVER_DIRS "${FW}/drivers/*")

target_sources(${PROJ_NAME}.elf PRIVATE
    ${FW_SOURCES}
    # FreeRTOS kernel, without a heap, and the tickless port
    "${FREERTOS_DIR}/tasks.c"
    "${FREERTOS_DIR}/queue.c"
    "${FREERTOS_DIR}/list.c"
    "${FW}/freertos/port.c"
    "${FW}/freertos/portasm.S"
    # XCP server (protocol core and the XCP_MEAS symbol records)
    "${BASE_DIR}/xcp/xcp_core.c"
    "${BASE_DIR}/xcp/xcp_symbols.c"
    # Start-up code
    "${BASE_DIR}/src/Vector.c"
    "${BASE_DIR}/src/flashrchw.c"
    "${BASE_DIR}/src/MPC57xx__Interrupt_Init.c"
    "${BASE_DIR}/src/mode_entry.c"
)

# firmware/ first: its FreeRTOSConfig.h and xcp_cfg.h are the ones to find
target_include_directories(${PROJ_NAME}.elf BEFORE PRIVATE
    "${FW}/freertos"
    "${FW}/xcp"
    "${FW}/application"
    "${PROJ_DIR}/hardware"
    ${DRIVER_DIRS}
    "${FREERTOS_DIR}/include"
    "${FREERTOS_DIR}/portable/GCC/MPC5744P"
    "${BASE_DIR}/xcp"
    "${BASE_DIR}/include"
)

target_compile_options(${PROJ_NAME}.elf PRIVATE $<$<COMPILE_LANGUAGE:C>:-O2>)

# GCC 4.9 has no __has_include, so name the XCP configuration header
target_compile_definitions(${PROJ_NAME}.elf PRIVATE XCP_CFG_HEADER="xcp_cfg.h")

# ld.lld would discard the xcp_symbols section (the XCP_MEAS records, only
# referenced through __start_xcp_symbols) with --gc-sections; GNU ld keeps it
if(TOOLCHAIN STREQUAL "llvm")
    target_link_options(${PROJ_NAME}.elf PRIVATE "-Wl,-z,nostart-stop-gc")
endif()

########################################################################
# A2L file for the XCP master
########################################################################

# xcp-a2l reads the addresses and sizes of the variables from the map file
# (in the build directory), the ELF file (DWARF types, xcp_symbols section)
# and an nm symbol list.
if(TOOLCHAIN STREQUAL "gcc")
    set(NM "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}nm")
else()
    set(NM "${LLVM_TOOL_PREFIX}llvm-nm${HOST_EXE}")
endif()
set(A2L_FILE "${PROJ_DIR}/${PROJ_NAME}.a2l")
set(SYM_FILE "${PROJ_DIR}/${PROJ_NAME}.sym")

find_program(XCP_A2L "xcp-a2l")
if(XCP_A2L)
    add_custom_target(${DEVKIT_TARGET_PREFIX}a2l
        # Data symbols: "address size type name"
        COMMAND sh -c "\"$1\" -S --defined-only \"$2\" | awk 'NF == 4 && $3 ~ /^[bBdDgGsS]$/' > \"$3\""
                sh "${NM}" $<TARGET_FILE:${PROJ_NAME}.elf> "${SYM_FILE}"
        COMMAND ${XCP_A2L} --map "${CMAKE_CURRENT_BINARY_DIR}/${PROJ_NAME}.map"
                --elf $<TARGET_FILE:${PROJ_NAME}.elf> --sym "${SYM_FILE}" --out "${A2L_FILE}"
        DEPENDS ${PROJ_NAME}.elf
        COMMENT "Generating A2L file"
        VERBATIM
    )
else()
    add_custom_target(${DEVKIT_TARGET_PREFIX}a2l
        COMMAND ${CMAKE_COMMAND} -E echo "Error: xcp-a2l not found. Configure with -DXCP_A2L=/path/to/xcp-a2l."
        COMMAND ${CMAKE_COMMAND} -E false
    )
endif()
