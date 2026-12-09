########################################################################
# TickBench
#
# The CMake counterpart of this directory's Makefile, for one variant. It
# builds src/ (found by cmake/devkit.cmake) with the FreeRTOS kernel and
# MPC5744P port and the start-up sources of ../Hello_World_FreeRTOS,
# without a heap. Its include/ comes first, so its FreeRTOSConfig.h is the
# one found.
#
#   cmake -B build-llvm && cmake --build build-llvm
#   cmake -B build-tickless -DBENCH_VARIANT=tickless && cmake --build build-tickless
#
# The benchmark (all five variants in QEMU) runs from the Makefile.
########################################################################

cmake_minimum_required(VERSION 3.15)

set(MCU "MPC5744P")

get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)

include("${E200MK_DIR}/cmake/devkit.cmake")

get_filename_component(BASE_DIR "${PROJ_DIR}/../Hello_World_FreeRTOS" ABSOLUTE)
set(FREERTOS_DIR      "${BASE_DIR}/FreeRTOS")
set(FREERTOS_PORT_DIR "${FREERTOS_DIR}/portable/GCC/MPC5744P")

target_sources(${PROJ_NAME}.elf PRIVATE
    "${FREERTOS_DIR}/tasks.c"
    "${FREERTOS_DIR}/queue.c"
    "${FREERTOS_DIR}/list.c"
    "${FREERTOS_PORT_DIR}/port.c"
    "${FREERTOS_PORT_DIR}/portasm.S"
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

# Variant (include/bench.h)
set(BENCH_VARIANTS tick1k tick10k idle1k timer1k tickless)
set(BENCH_VARIANT "tick1k" CACHE STRING "TickBench variant: ${BENCH_VARIANTS}")
list(FIND BENCH_VARIANTS "${BENCH_VARIANT}" BENCH_INDEX)
if(BENCH_INDEX LESS 0)
    message(FATAL_ERROR "BENCH_VARIANT must be one of ${BENCH_VARIANTS}, not '${BENCH_VARIANT}'")
endif()
math(EXPR BENCH_NUMBER "${BENCH_INDEX} + 1")
target_compile_definitions(${PROJ_NAME}.elf PRIVATE BENCH_VARIANT=${BENCH_NUMBER})

# No dynamic allocation in the image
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
