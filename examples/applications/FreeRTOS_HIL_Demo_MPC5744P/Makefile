########################################################################
# FreeRTOS_HIL_Demo_MPC5744P
#
# The board tests its own peripherals through jumpers. See README.md.
#
# main.c and the interrupt vectors are in src/ (found by include.mk), the
# drivers and the application in firmware/. The FreeRTOS kernel, the XCP server, the register header and the start-up code are those of
# FreeRTOS_XCP_MPC5744P, used from there.
#
#   make                    - Build with clang (ELF, HEX, BIN, S19)
#   make TOOLCHAIN=gcc      - Build with NXP GCC (make clean when switching)
#   make a2l                - Also write the A2L file (needs xcp-a2l)
#   make dbc                - Write the DBC file from host/make_dbc.py
#   make flash              - Flash to board (requires opensda)
#   make test-unit          - Host tests of the code without registers
#   make test-sil           - The self-tests in QEMU, with a virtual harness
#   make test-hil           - The tests on the board (CAN, UART)
#   make test-hil-endurance - The same for an hour (HOURS=24 for a day)
#   make report             - reports/report.md from the last results
#   make clean              - Remove build artifacts
########################################################################

# Target microcontroller model
MCU := MPC5744P

# Path to the repository root directory
E200MK_DIR := ../../..

# This directory, as include.mk works it out
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

# The project that has the kernel, the XCP server and the start-up code
BASE_DIR          := ${realpath ${PROJ_DIR}/../FreeRTOS_XCP_MPC5744P}
FREERTOS_DIR      := ${BASE_DIR}/FreeRTOS
FREERTOS_PORT_DIR := ${FREERTOS_DIR}/portable/GCC/MPC5744P
FW                := ${PROJ_DIR}/firmware
DRIVER_DIRS       := ${wildcard ${FW}/drivers/*}

SRC_C := ${wildcard ${FW}/application/*.c ${FW}/xcp/*.c}
SRC_C += ${wildcard ${addsuffix /*.c,${DRIVER_DIRS}}}
SRC_C += ${addprefix ${FREERTOS_DIR}/,tasks.c queue.c list.c}
SRC_C += ${FW}/freertos/port.c
SRC_C += ${addprefix ${BASE_DIR}/xcp/,xcp_core.c xcp_symbols.c}
SRC_C += ${addprefix ${BASE_DIR}/src/,Vector.c flashrchw.c MPC57xx__Interrupt_Init.c mode_entry.c}
SRC_S := ${FW}/freertos/portasm.S

# firmware/ first: its FreeRTOSConfig.h and xcp_cfg.h are the ones to find
INCLUDE := ${FW}/freertos ${FW}/xcp ${FW}/application ${PROJ_DIR}/hardware
INCLUDE += ${DRIVER_DIRS}
INCLUDE += ${FREERTOS_DIR}/include ${FREERTOS_PORT_DIR}
INCLUDE += ${BASE_DIR}/xcp ${BASE_DIR}/include

# GCC 4.9 has no __has_include, so name the XCP configuration header
SYMBOLS := XCP_CFG_HEADER='"xcp_cfg.h"'

# Two 1 ms tasks with floating point, on top of the interrupts
C_FLAGS := -O2

# The toolchain, as include.mk defaults it
TOOLCHAIN ?= llvm

# ld.lld would discard the xcp_symbols section (the XCP_MEAS records, only
# referenced through __start_xcp_symbols) with --gc-sections; GNU ld keeps it
ifeq (${TOOLCHAIN},llvm)
LD_FLAGS := -Wl,-z,nostart-stop-gc
endif

# Include the main build system
include ${E200MK_DIR}/make/include.mk

# The kernel and the XCP server are compiled with the configuration of this
# project: build them again when it changes
${OBJS}: ${FW}/freertos/FreeRTOSConfig.h ${FW}/xcp/xcp_cfg.h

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

########################################################################
# DBC file and tests
########################################################################

# Any Python 3.11. make venv makes one with matplotlib, for the plots
VENV   ?= ${PROJ_DIR}/venv_hil
PYTHON ?= ${if ${wildcard ${VENV}/bin/python},${VENV}/bin/python,python3}
HOSTCC ?= cc
HOURS  ?= 1
CAN0   ?= can0
CAN1   ?= can1
UART   ?= /dev/ttyACM0
HIL_ARGS ?= --can0 ${CAN0} --can1 ${CAN1} --uart ${UART}

.PHONY: venv dbc test-unit test-sil test-hil test-hil-endurance report
venv:
	python3 -m venv "${VENV}"
	"${VENV}/bin/pip" install -r host/requirements.txt

dbc:
	${PYTHON} host/make_dbc.py "${BIN_ROOT}.dbc"

test-unit:
	HOSTCC="${HOSTCC}" ${PYTHON} -m unittest discover -s tests/unit

test-sil: ${ELF} a2l
	${PYTHON} sil/run_sil.py --elf "${ELF}" --a2l "${A2L}"

test-hil:
	${PYTHON} host/hil_runner.py --a2l "${A2L}" ${HIL_ARGS}

test-hil-endurance:
	${PYTHON} host/hil_runner.py --a2l "${A2L}" --hours ${HOURS} ${HIL_ARGS}

report:
	${PYTHON} host/report.py reports

clean: clean-a2l
.PHONY: clean-a2l
clean-a2l:
	-${RM} ${A2L} ${SYM}
	-${RM} ${OBJS:.o=.d} ${OBJS:.o=.o.args}
