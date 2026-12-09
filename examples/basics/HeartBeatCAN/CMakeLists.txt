########################################################################
# HeartBeatCAN
#
# CMake counterpart of the Makefile. src/ is picked up by
# cmake/devkit.cmake. The forked kernel, the port, and the drivers are
# listed here. There is no heap.
########################################################################

cmake_minimum_required(VERSION 3.15)

set(MCU "MPC5744P")
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)
include("${E200MK_DIR}/cmake/devkit.cmake")

get_filename_component(BASE_DIR "${PROJ_DIR}/../Hello_World_FreeRTOS" ABSOLUTE)
set(FREERTOS_DIR "${BASE_DIR}/FreeRTOS")
set(FREERTOS_PORT_DIR "${FREERTOS_DIR}/portable/GCC/MPC5744P")

target_sources(${PROJ_NAME}.elf PRIVATE
    "${PROJ_DIR}/FreeRTOS/tasks.c"
    "${PROJ_DIR}/port/port.c"
    "${PROJ_DIR}/port/freertos_tickless.c"
    "${PROJ_DIR}/port/tickless_time.c"
    "${PROJ_DIR}/port/wait.S"
    "${PROJ_DIR}/drivers/stm.c"
    "${PROJ_DIR}/drivers/flexcan.c"
    "${PROJ_DIR}/drivers/adc.c"
    "${PROJ_DIR}/drivers/etimer_pwm.c"
    "${FREERTOS_DIR}/queue.c"
    "${FREERTOS_DIR}/list.c"
    "${FREERTOS_PORT_DIR}/portasm.S"
    "${BASE_DIR}/src/Vector.c"
    "${BASE_DIR}/src/flashrchw.c"
    "${BASE_DIR}/src/MPC57xx__Interrupt_Init.c"
    "${BASE_DIR}/src/mode_entry.c"
)

target_include_directories(${PROJ_NAME}.elf BEFORE PRIVATE
    "${PROJ_DIR}/include"
    "${PROJ_DIR}/drivers"
    "${PROJ_DIR}/port"
    "${FREERTOS_DIR}/include"
    "${FREERTOS_PORT_DIR}"
    "${BASE_DIR}/include"
)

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
