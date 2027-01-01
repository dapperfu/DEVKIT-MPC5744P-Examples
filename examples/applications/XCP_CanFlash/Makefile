########################################################################
# XCP_CanFlash
#
# Buttons, potentiometer and RGB LED in a CAN message, and an XCP server on
# CAN to read them and to program the flash. See description.txt.
#
# Besides src/ (found by include.mk) the project builds the XCP server in
# xcp/, and the bootloader in XCP_CanFlash_Boot/.
#
#   make                  - Build with clang (ELF, HEX, BIN, S19)
#   make TOOLCHAIN=gcc    - Build with NXP GCC (run make clean when switching)
#   make a2l              - Also write the A2L file of the XCP variables
#                           (needs xcp-a2l from xcp-tooling on PATH, or
#                           XCP_A2L=/path/to/xcp-a2l)
#   make clean            - Remove build artifacts
#   make flash-boot       - Flash the bootloader to the board (requires
#                           opensda). Needed once.
#   make flash-can        - Flash the application over CAN with xcp_flash.py
#                           (CAN=can0 is the SocketCAN interface)
#   make flash            - Flash the application alone to the board (requires
#                           opensda). This erases the bootloader.
#   make sim-test         - Test the flash programming in a simulator (needs
#                           E200_RS=/path/to/e200-rs, see sim_test.py)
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
# The bootloader, and flash programming over CAN
########################################################################

BOOT_DIR := ${PROJ_DIR}/XCP_CanFlash_Boot
CAN      ?= can0
E200_RS  ?=

# After this project's ELF file, so that only one make builds the EWL
.PHONY: boot flash-boot flash-can sim-test
all: boot
boot: ${ELF}
	${MAKE} -C "${BOOT_DIR}"

flash-boot: boot
	${MAKE} -C "${BOOT_DIR}" flash

flash-can: ${HEX}
	./xcp_flash.py --can "${CAN}" "${HEX}"

sim-test: ${HEX} boot
	./sim_test.py --e200-rs "${E200_RS}"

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
	${MAKE} -C "${BOOT_DIR}" a2l

# Data symbols: "address size type name"
${SYM}: ${ELF}
	${NM} -S --defined-only $< | awk 'NF == 4 && $$3 ~ /^[bBdDgGsS]$$/' > "$@"

${A2L}: ${ELF} ${SYM}
	${XCP_A2L} --map "${BIN_ROOT}.map" --elf "${ELF}" --sym "${SYM}" --out "$@"

# Run the program on e200-rs, the emulator of the board, and check
# its CAN and XCP output. Needs e200-sim (github.com/dapperfu/e200-emu-rs) in
# PATH, or: make sil-test E200_SIM=/path/to/e200-sim
.PHONY: sil-test
sil-test: ${ELF}
	./sil_test.py --nm "${NM}" "${ELF}"

clean: clean-a2l clean-boot
.PHONY: clean-a2l clean-boot
clean-boot:
	${MAKE} -C "${BOOT_DIR}" clean
clean-a2l:
	-${RM} ${A2L} ${SYM}
	-${RM} ${OBJS:.o=.d} ${OBJS:.o=.o.args}
