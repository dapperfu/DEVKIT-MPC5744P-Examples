# XCP_CanFlash_Boot
#
# The XCP on CAN bootloader of the XCP_CanFlash example. See ../description.txt.
#
#   make                  - Build with clang (ELF, HEX, BIN, S19)
#   make TOOLCHAIN=gcc    - Build with NXP GCC (run make clean when switching)
#   make a2l              - Also write the A2L file (needs xcp-a2l)
#   make clean            - Remove build artifacts
#   make flash            - Flash to board (requires opensda). This erases the
#                           application.
########################################################################

# Target microcontroller model
MCU := MPC5744P

# Path to the repository root directory
E200MK_DIR := ../../../..

# This directory, as include.mk works it out
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

# The application, whose drivers the bootloader shares
APP_DIR := ${realpath ${PROJ_DIR}/..}

SRC_C := ${APP_DIR}/src/can.c
SRC_C += ${APP_DIR}/src/flash_map.c
SRC_C += ${APP_DIR}/src/flashrchw.c
SRC_C += ${APP_DIR}/src/mode_entry.c
SRC_C += ${APP_DIR}/src/xcp_pgm.c

# This project's headers come before the application's of the same name
INCLUDE := ${PROJ_DIR}/include
INCLUDE += ${APP_DIR}/include
INCLUDE += ${APP_DIR}/xcp

# GCC 4.9 has no __has_include, so name the XCP configuration header
SYMBOLS := XCP_CFG_HEADER='"xcp_cfg.h"'

# The flash layout: 32 KB from 0x00F98000
FLASH_LD := ${PROJ_DIR}/boot_flash.ld

# Include the main build system
include ${E200MK_DIR}/make/include.mk

${ELF}: ${FLASH_LD}

########################################################################
# A2L file for the XCP master, as in ../Makefile
########################################################################

XCP_A2L ?= xcp-a2l
A2L     := ${BIN_ROOT}.a2l
SYM     := ${BIN_ROOT}.sym

.PHONY: a2l
a2l: ${A2L}

${SYM}: ${ELF}
	${NM} -S --defined-only $< | awk 'NF == 4 && $$3 ~ /^[bBdDgGsS]$$/' > "$@"

${A2L}: ${ELF} ${SYM}
	${XCP_A2L} --map "${BIN_ROOT}.map" --elf "${ELF}" --sym "${SYM}" --out "$@"

clean: clean-a2l
.PHONY: clean-a2l
clean-a2l:
	-${RM} ${A2L} ${SYM}
	-${RM} ${OBJS:.o=.d} ${OBJS:.o=.o.args}
