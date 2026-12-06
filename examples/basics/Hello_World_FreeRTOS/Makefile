########################################################################
# Hello_World_FreeRTOS
#
# The three colours of the RGB LED blink under FreeRTOS, each in a task of
# its own: red at 0.5 Hz, green at 1 Hz, blue at 2 Hz. See description.txt.
#
# Besides src/ (found by include.mk) the project builds the FreeRTOS kernel
# in FreeRTOS/ with its MPC5744P port.
#
#   make                  - Build with clang (ELF, HEX, BIN, S19)
#   make TOOLCHAIN=gcc    - Build with NXP GCC (run make clean when switching)
#   make clean            - Remove build artifacts
#   make flash            - Flash to board (requires opensda_flasher)
########################################################################

# Target microcontroller model
MCU := MPC5744P

# Path to the repository root directory
E200MK_DIR := ../../..

# This directory, as include.mk works it out
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

FREERTOS_DIR      := ${PROJ_DIR}/FreeRTOS
FREERTOS_PORT_DIR := ${FREERTOS_DIR}/portable/GCC/MPC5744P

# FreeRTOS kernel, heap and port
SRC_C := ${FREERTOS_DIR}/tasks.c
SRC_C += ${FREERTOS_DIR}/queue.c
SRC_C += ${FREERTOS_DIR}/list.c
SRC_C += ${FREERTOS_DIR}/portable/MemMang/heap_4.c
SRC_C += ${FREERTOS_PORT_DIR}/port.c
SRC_S := ${FREERTOS_PORT_DIR}/portasm.S

INCLUDE := ${FREERTOS_DIR}/include
INCLUDE += ${FREERTOS_PORT_DIR}

# Include the main build system
include ${E200MK_DIR}/make/include.mk
