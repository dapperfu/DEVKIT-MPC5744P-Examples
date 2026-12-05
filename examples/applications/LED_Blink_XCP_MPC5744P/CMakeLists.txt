########################################################################
# LED_Blink_XCP_MPC5744P
#
# The CMake counterpart of this directory's Makefile. Besides src/ (found by
# cmake/devkit.cmake) the project builds the FreeRTOS kernel in FreeRTOS/
# with its MPC5744P port, and the XCP server in xcp/.
#
# Build with GCC (default) or LLVM, one build directory per toolchain:
#   cmake -B build-gcc && cmake --build build-gcc
#   cmake -B build-llvm -DTOOLCHAIN=llvm -DLLVM_TOOLCHAIN_DIR=/path/to/llvm
#   cmake --build build-llvm
# Give the toolchain as -D options: CMake keeps them for the re-configure it
# runs during cmake --build, but not environment variables.
#
# The ELF, HEX, BIN and S19 files are written to this directory.
#
# The build also writes the A2L file of the XCP variables when xcp-a2l from
# xcp-tooling is on PATH, or given with -DXCP_A2L=/path/to/xcp-a2l when
# configuring. Without it only "cmake --build <dir> --target a2l" fails.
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
# FreeRTOS and the XCP server
########################################################################

set(FREERTOS_DIR      "${PROJ_DIR}/FreeRTOS")
set(FREERTOS_PORT_DIR "${FREERTOS_DIR}/portable/GCC/MPC5744P")
set(XCP_DIR           "${PROJ_DIR}/xcp")

target_sources(${PROJ_NAME}.elf PRIVATE
    # FreeRTOS kernel, heap and port
    "${FREERTOS_DIR}/tasks.c"
    "${FREERTOS_DIR}/queue.c"
    "${FREERTOS_DIR}/list.c"
    "${FREERTOS_DIR}/portable/MemMang/heap_4.c"
    "${FREERTOS_PORT_DIR}/port.c"
    "${FREERTOS_PORT_DIR}/portasm.S"
    # XCP server (protocol core and the XCP_MEAS symbol records)
    "${XCP_DIR}/xcp_core.c"
    "${XCP_DIR}/xcp_symbols.c"
)

target_include_directories(${PROJ_NAME}.elf PRIVATE
    "${FREERTOS_DIR}/include"
    "${FREERTOS_PORT_DIR}"
    "${XCP_DIR}"
)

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
    set(NM "${LLVM_TOOLCHAIN_DIR}/bin/llvm-nm")
endif()
set(A2L_FILE "${PROJ_DIR}/${PROJ_NAME}.a2l")
set(SYM_FILE "${PROJ_DIR}/${PROJ_NAME}.sym")

find_program(XCP_A2L "xcp-a2l")
if(XCP_A2L)
    # ALL: the addresses are those of one build, so write it with the HEX file
    add_custom_target(${DEVKIT_TARGET_PREFIX}a2l ALL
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
