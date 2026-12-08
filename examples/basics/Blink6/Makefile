########################################################################
# Blink6
#
# Six LEDs on header J4 blink under FreeRTOS, each in a task of its own:
# J4-04 at 0.5 Hz, doubling up to J4-14 at 16 Hz, with J4-16 held low.
# See description.txt.
#
# Besides src/ (found by include.mk) the project builds the FreeRTOS kernel
# in FreeRTOS/ with its MPC5744P port.
#
#   make                  - Build with clang (ELF, HEX, BIN, S19)
#   make TOOLCHAIN=gcc    - Build with NXP GCC (run make clean when switching)
#   make clean            - Remove build artifacts
#   make flash            - Flash to board (requires opensda)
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
