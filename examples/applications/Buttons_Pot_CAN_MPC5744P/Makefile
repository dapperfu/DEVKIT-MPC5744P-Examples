########################################################################
# Buttons_Pot_CAN_MPC5744P
#
# Buttons, potentiometer and RGB LED in a CAN message, and an XCP server on
# CAN to read them. See description.txt.
#
# Besides src/ (found by include.mk) the project builds the XCP server in
# xcp/.
#
#   make                  - Build with clang (ELF, HEX, BIN, S19)
#   make TOOLCHAIN=gcc    - Build with NXP GCC (run make clean when switching)
#   make a2l              - Also write the A2L file of the XCP variables
#                           (needs xcp-a2l from xcp-tooling on PATH, or
#                           XCP_A2L=/path/to/xcp-a2l)
#   make clean            - Remove build artifacts
#   make flash            - Flash to board (requires opensda_flasher)
########################################################################

# Target microcontroller model
MCU := MPC5744P

# Path to the repository root directory
E200MK_DIR := ../../..

# This directory, as include.mk works it out
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

XCP_DIR := ${PROJ_DIR}/xcp

# XCP server (protocol core and the XCP_MEAS symbol records)
SRC_C := ${XCP_DIR}/xcp_core.c
SRC_C += ${XCP_DIR}/xcp_symbols.c

INCLUDE := ${XCP_DIR}

# GCC 4.9 has no __has_include, so name the XCP configuration header
SYMBOLS := XCP_CFG_HEADER='"xcp_cfg.h"'

# The toolchain, as include.mk defaults it
TOOLCHAIN ?= llvm

# ld.lld would discard the xcp_symbols section (the XCP_MEAS records, only
# referenced through __start_xcp_symbols) with --gc-sections; GNU ld keeps it
ifeq (${TOOLCHAIN},llvm)
LD_FLAGS := -Wl,-z,nostart-stop-gc
endif

# Include the main build system
include ${E200MK_DIR}/make/include.mk

########################################################################
# A2L file for the XCP master
########################################################################

# xcp-a2l reads the addresses and sizes of the variables from the map file,
# the ELF file (DWARF types, xcp_symbols section) and an nm symbol list.
XCP_A2L ?= xcp-a2l
A2L     := ${BIN_ROOT}.a2l
SYM     := ${BIN_ROOT}.sym

.PHONY: a2l
a2l: ${A2L}

# Data symbols: "address size type name"
${SYM}: ${ELF}
	${NM} -S --defined-only $< | awk 'NF == 4 && $$3 ~ /^[bBdDgGsS]$$/' > "$@"

${A2L}: ${ELF} ${SYM}
	${XCP_A2L} --map "${BIN_ROOT}.map" --elf "${ELF}" --sym "${SYM}" --out "$@"

# Run the program in QEMU and check its CAN and XCP output. Needs the e200
# QEMU fork (see qemu_test.py): make qemu-test QEMU=/path/to/qemu-system-ppc
QEMU ?= qemu-system-ppc
.PHONY: qemu-test
qemu-test: ${ELF}
	./qemu_test.py --qemu "${QEMU}" --nm "${NM}" "${ELF}"

clean: clean-a2l
.PHONY: clean-a2l
clean-a2l:
	-${RM} ${A2L} ${SYM}
	-${RM} ${OBJS:.o=.d} ${OBJS:.o=.o.args}
