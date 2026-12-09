########################################################################
# Heartbeat
#
# Four CAN heartbeat counters on FlexCAN_0 and the three colours of the RGB
# LED, from eight statically allocated FreeRTOS tasks. See README.md.
#
# Reused, not copied: the FreeRTOS V11.2.0 kernel and MPC5744P port, the
# board headers and the start-up sources of ../Hello_World_FreeRTOS. This
# project has its own FreeRTOSConfig.h (include/, searched first), its own
# INTC vector table (src/, with the FlexCAN_0 handlers) and no heap file.
#
#   make                  - Build with clang (ELF, HEX, BIN, S19), check that
#                           no allocator is linked, write the RAM report
#   make TOOLCHAIN=gcc    - Build with NXP GCC (run make clean when switching)
#   make BOARD_REV=B      - CAN for a Rev. B board (default E)
#   make ram-report       - Print the RAM report
#   make unit-test        - Host unit tests of the counters and serialisation
#   make dbc-test         - Check dbc/heartbeats.dbc with cantools
#   make tool-test        - Check tools/analyze_candump.py on synthetic logs
#   make sil-test         - SIL tests in QEMU (QEMU=..., QEMU_SRC=...);
#                           HB_WINDOW_S=N shortens the 60 s window
#   make check            - unit-test, dbc-test, tool-test, mypy, sil-test
#   make clean            - Remove build artifacts
#   make flash            - Flash to board (requires opensda)
########################################################################

# Target microcontroller model
MCU := MPC5744P

# Path to the repository root directory
E200MK_DIR := ../../..

# This directory, as include.mk works it out
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

# The example whose kernel, port, headers and start-up sources are reused
BASE_DIR          := ${realpath ${PROJ_DIR}/../Hello_World_FreeRTOS}
FREERTOS_DIR      := ${BASE_DIR}/FreeRTOS
FREERTOS_PORT_DIR := ${FREERTOS_DIR}/portable/GCC/MPC5744P

# FreeRTOS kernel and port. No portable/MemMang/heap_*.c: static only
# (HB-MEM-001).
SRC_C := ${FREERTOS_DIR}/tasks.c
SRC_C += ${FREERTOS_DIR}/queue.c
SRC_C += ${FREERTOS_DIR}/list.c
SRC_C += ${FREERTOS_PORT_DIR}/port.c
SRC_S := ${FREERTOS_PORT_DIR}/portasm.S

# Start-up sources: exception vectors, the boot header, INTC set-up, clocks
SRC_C += ${BASE_DIR}/src/Vector.c
SRC_C += ${BASE_DIR}/src/flashrchw.c
SRC_C += ${BASE_DIR}/src/MPC57xx__Interrupt_Init.c
SRC_C += ${BASE_DIR}/src/mode_entry.c

# This project's headers first, so its FreeRTOSConfig.h is the one found
INCLUDE := ${PROJ_DIR}/include
INCLUDE += ${FREERTOS_DIR}/include
INCLUDE += ${FREERTOS_PORT_DIR}
INCLUDE += ${BASE_DIR}/include

# Board revision (HB-BRD-001)
BOARD_REV ?= E
ifeq (${BOARD_REV},B)
SYMBOLS := BOARD_REV_B
else ifneq (${BOARD_REV},E)
${error BOARD_REV must be E or B, not '${BOARD_REV}'}
endif

# Include the main build system
include ${E200MK_DIR}/make/include.mk

########################################################################
# Static allocation check and RAM report (HB-MEM-004, HB-MEM-005)
########################################################################

PYTHON3     ?= python3
VENV        := venv_Heartbeat
RAM_REPORT  := ${BIN_ROOT}.ram.txt
STATIC_OK   := ${BIN_ROOT}.static-ok
FORBIDDEN   := malloc calloc realloc free pvPortMalloc vPortFree

all: ${STATIC_OK} ${RAM_REPORT}

# The build fails when an allocator is in the image: nm lists every
# defined or undefined symbol of the linked ELF.
${STATIC_OK}: ${ELF}
	@found=$$(${NM} "${ELF}" | awk '{ print $$NF }' | grep -x -E '${subst ${space},|,${FORBIDDEN}}' || true); \
	if [ -n "$${found}" ]; then \
		echo "error: dynamic allocation linked into ${ELF}: $${found}" >&2; exit 1; \
	fi
	@if grep -q -E 'heap_[1-5]\.o' "${BIN_ROOT}.map"; then \
		echo "error: a FreeRTOS heap is linked into ${ELF}" >&2; exit 1; \
	fi
	@echo "static allocation: no ${FORBIDDEN} and no FreeRTOS heap in ${ELF}"
	@touch "$@"

empty :=
space := ${empty} ${empty}

# The virtual environment: made by the venv module, so no package download
# is needed for the build. The tests install their packages into it.
${VENV}:
	${PYTHON3} -m venv "$@"

${VENV}/.installed: ${VENV} requirements.txt
	${VENV}/bin/pip install -q -r requirements.txt
	@touch "$@"

# The stack high-water marks of the last SIL run, when there is one
STACK_HWM := tests/build/stack_hwm.json

${RAM_REPORT}: ${ELF} tools/ram_report.py tools/elf32.py ${wildcard ${STACK_HWM}} | ${VENV}
	${VENV}/bin/python tools/ram_report.py --nm "${NM}" --map "${BIN_ROOT}.map" --hwm "${STACK_HWM}" "${ELF}" > "$@"

.PHONY: ram-report
ram-report: ${RAM_REPORT}
	@cat "${RAM_REPORT}"

########################################################################
# Tests (docs/verification.md)
########################################################################

HOST_CC   ?= cc
TEST_DIR  := tests/build
TEST_CFLAGS := -std=c99 -Wall -Wextra -Werror -pedantic -Iinclude

${TEST_DIR}:
	mkdir -p "$@"

${TEST_DIR}/test_%: tests/test_%.c src/heartbeat_codec.c include/heartbeats.h include/heartbeat_config.h | ${TEST_DIR}
	${HOST_CC} ${TEST_CFLAGS} -o "$@" "tests/test_$*.c" src/heartbeat_codec.c

.PHONY: unit-test dbc-test tool-test mypy sil-test check
unit-test: ${TEST_DIR}/test_counters ${TEST_DIR}/test_serialization
	${TEST_DIR}/test_counters
	${TEST_DIR}/test_serialization

dbc-test: ${VENV}/.installed
	${VENV}/bin/pytest -q tests/test_dbc.py

tool-test: ${VENV}/.installed
	${VENV}/bin/pytest -q tests/test_analyze_candump.py

mypy: ${VENV}/.installed
	${VENV}/bin/mypy --strict tools tests

# QEMU: the e200 fork's qemu-system-ppc. QEMU_SRC: its source tree, for
# scripts/e200_sil.py and plans/devkit-mpc5744p-nets.tsv. The tests run in
# a user and network namespace of their own (unshare -Urn) with a vcan
# interface: no root, nothing left behind.
QEMU     ?= ${or ${shell command -v qemu-system-ppc 2>/dev/null},/opt/e200-toolchain/bin/qemu-system-ppc}
QEMU_SRC ?=
SIL_ENV  := HB_QEMU="${QEMU}" HB_QEMU_SRC="${QEMU_SRC}" HB_ELF="${PROJ_DIR}/${ELF}" HB_NM="${NM}"

sil-test: ${ELF} ${VENV}/.installed
	${SIL_ENV} unshare -Urn ${VENV}/bin/pytest -v tests/test_heartbeats.py tests/test_led_timing.py


check: unit-test dbc-test tool-test mypy sil-test

clean: clean-heartbeat
.PHONY: clean-heartbeat
clean-heartbeat:
	-${RM} ${RAM_REPORT} ${STATIC_OK}
	-${RM} ${OBJS:.o=.d} ${OBJS:.o=.o.args}
	-${RM} -r ${TEST_DIR}
