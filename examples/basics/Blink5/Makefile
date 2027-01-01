########################################################################
# Blink5
#
# LEDs on header J1 blink under FreeRTOS: J1-12 at 2 Hz, doubling up to
# J1-04 at 32 Hz, with J1-16 held low. Each LED's enable, frequency and
# duty cycle are XCP parameters on CAN. See description.txt.
#
# Besides src/ (found by include.mk) the project builds the FreeRTOS kernel
# in FreeRTOS/ with its MPC5744P port, and the XCP server in xcp/.
#
#   make                  - Build with clang (ELF, HEX, BIN, S19), and the
#                           A2L file of the XCP variables that belongs to
#                           them (needs xcp-a2l from xcp-tooling on PATH, or
#                           XCP_A2L=/path/to/xcp-a2l; without it make warns
#                           and builds the rest)
#   make TOOLCHAIN=gcc    - Build with NXP GCC (run make clean when switching)
#   make a2l              - Write the A2L file; an error without xcp-a2l
#   make sil-test         - Run the program on e200-rs and check it over XCP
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
XCP_DIR           := ${PROJ_DIR}/xcp

# FreeRTOS kernel, heap and port
SRC_C := ${FREERTOS_DIR}/tasks.c
SRC_C += ${FREERTOS_DIR}/queue.c
SRC_C += ${FREERTOS_DIR}/list.c
SRC_C += ${FREERTOS_DIR}/portable/MemMang/heap_4.c
SRC_C += ${FREERTOS_PORT_DIR}/port.c
SRC_S := ${FREERTOS_PORT_DIR}/portasm.S

# XCP server (protocol core and the XCP_MEAS symbol records)
SRC_C += ${XCP_DIR}/xcp_core.c
SRC_C += ${XCP_DIR}/xcp_symbols.c

INCLUDE := ${FREERTOS_DIR}/include
INCLUDE += ${FREERTOS_PORT_DIR}
INCLUDE += ${XCP_DIR}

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

# The addresses in the A2L file are those of one build, so the default
# target writes it with the HEX file
ifneq (${shell command -v ${XCP_A2L} 2>/dev/null},)
all: ${A2L}
else
all: a2l-missing
.PHONY: a2l-missing
a2l-missing:
	@echo "Warning: ${XCP_A2L} not found, ${notdir ${A2L}} not written. Set XCP_A2L=/path/to/xcp-a2l." >&2
endif

# Data symbols: "address size type name"
${SYM}: ${ELF}
	${NM} -S --defined-only $< | awk 'NF == 4 && $$3 ~ /^[bBdDgGsS]$$/' > "$@"

${A2L}: ${ELF} ${SYM}
	${XCP_A2L} --map "${BIN_ROOT}.map" --elf "${ELF}" --sym "${SYM}" --out "$@"

# Run the program on e200-rs, the emulator of the board, and check
# its calibrations over XCP. Needs e200-sim (github.com/dapperfu/e200-emu-rs) in
# PATH, or: make sil-test E200_SIM=/path/to/e200-sim
.PHONY: sil-test
sil-test: ${ELF}
	./sil_test.py --nm "${NM}" "${ELF}"

clean: clean-a2l
.PHONY: clean-a2l
clean-a2l:
	-${RM} ${A2L} ${SYM}
	-${RM} ${OBJS:.o=.d} ${OBJS:.o=.o.args}
