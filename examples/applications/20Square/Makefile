########################################################################
# 20Square
#
# Twenty concurrent square waves on the DEVKIT-MPC5744P Rev E: ten
# autonomous FlexPWM outputs and ten CPU-driven GPIO outputs, with five
# GPIO execution modes, measured CPU workloads and a host/SIL analysis
# pipeline. See README.md.
#
# Reused, not copied: FreeRTOS V11.2.0 and the MPC5744P port, board
# headers and start-up of ../../basics/Hello_World_FreeRTOS. This project
# owns FreeRTOSConfig.h, the INTC vector table and has no heap file.
#
#   make              - Build (ELF, HEX, BIN, S19), static-allocation check
#   make TOOLCHAIN=gcc
#   make unit-test    - Host tests (FlexPWM math, PIT quantize, heartbeat,
#                       jitter)
#   make sil-test     - SIL smoke in QEMU when QEMU_SRC is set
#   make check        - unit-test, mypy, sil-test
#   make bench        - Full matrix (long); not part of check
#   make clean
#   make flash
########################################################################

MCU := MPC5744P
E200MK_DIR := ../../..
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

BASE_DIR          := ${realpath ${PROJ_DIR}/../../basics/Hello_World_FreeRTOS}
FREERTOS_DIR      := ${BASE_DIR}/FreeRTOS
FREERTOS_PORT_DIR := ${FREERTOS_DIR}/portable/GCC/MPC5744P

SRC_C := ${FREERTOS_DIR}/tasks.c
SRC_C += ${FREERTOS_DIR}/queue.c
SRC_C += ${FREERTOS_DIR}/list.c
SRC_C += ${FREERTOS_PORT_DIR}/port.c
SRC_S := ${FREERTOS_PORT_DIR}/portasm.S

SRC_C += ${BASE_DIR}/src/Vector.c
SRC_C += ${BASE_DIR}/src/flashrchw.c
SRC_C += ${BASE_DIR}/src/MPC57xx__Interrupt_Init.c
SRC_C += ${BASE_DIR}/src/mode_entry.c

INCLUDE := ${PROJ_DIR}/include
INCLUDE += ${FREERTOS_DIR}/include
INCLUDE += ${FREERTOS_PORT_DIR}
INCLUDE += ${BASE_DIR}/include

include ${E200MK_DIR}/make/include.mk

########################################################################
# Static allocation check
########################################################################

PYTHON3     ?= python3
VENV        := venv_20Square
STATIC_OK   := ${BIN_ROOT}.static-ok
FORBIDDEN   := malloc calloc realloc free pvPortMalloc vPortFree

all: ${STATIC_OK}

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

${VENV}:
	${PYTHON3} -m venv "$@"

${VENV}/.installed: ${VENV} requirements.txt
	${VENV}/bin/pip install -q -r requirements.txt
	@touch "$@"

########################################################################
# Host tests
########################################################################

HOST_CC   ?= cc
TEST_DIR  := tests/build
TEST_CFLAGS := -std=c99 -Wall -Wextra -Werror -pedantic -Iinclude -Ianalysis

${TEST_DIR}:
	mkdir -p "$@"

${TEST_DIR}/test_flexpwm_math: tests/test_flexpwm_math.c src/flexpwm_math.c include/sq_flexpwm_math.h | ${TEST_DIR}
	${HOST_CC} ${TEST_CFLAGS} -o "$@" tests/test_flexpwm_math.c src/flexpwm_math.c

${TEST_DIR}/test_pit_quantize: tests/test_pit_quantize.c src/pit_math.c include/sq_pit_math.h | ${TEST_DIR}
	${HOST_CC} ${TEST_CFLAGS} -o "$@" tests/test_pit_quantize.c src/pit_math.c

${TEST_DIR}/test_heart_math: tests/test_heart_math.c src/heart_math.c include/sq_heart_math.h include/sq_config.h | ${TEST_DIR}
	${HOST_CC} ${TEST_CFLAGS} -o "$@" tests/test_heart_math.c src/heart_math.c

.PHONY: unit-test mypy sil-test check bench
PYTHONPATH := ${PROJ_DIR}

unit-test: ${TEST_DIR}/test_flexpwm_math ${TEST_DIR}/test_pit_quantize ${TEST_DIR}/test_heart_math ${VENV}/.installed
	${TEST_DIR}/test_flexpwm_math
	${TEST_DIR}/test_pit_quantize
	${TEST_DIR}/test_heart_math
	cd "${PROJ_DIR}" && PYTHONPATH="${PYTHONPATH}" ${VENV}/bin/pytest -q tests/test_jitter.py tests/test_pit_report.py

mypy: ${VENV}/.installed
	cd "${PROJ_DIR}" && PYTHONPATH="${PYTHONPATH}" ${VENV}/bin/mypy --strict analysis tests

QEMU     ?= ${or ${shell command -v qemu-system-ppc 2>/dev/null},/opt/e200-toolchain/bin/qemu-system-ppc}
QEMU_SRC ?=
SIL_ENV  := SQ_QEMU="${QEMU}" SQ_QEMU_SRC="${QEMU_SRC}" SQ_ELF="${PROJ_DIR}/${ELF}" SQ_NM="${NM}"

sil-test: ${ELF} ${VENV}/.installed
	cd "${PROJ_DIR}" && ${SIL_ENV} PYTHONPATH="${PYTHONPATH}" ${VENV}/bin/pytest -v tests/test_sil_smoke.py

check: unit-test mypy sil-test

bench: ${VENV}/.installed
	cd "${PROJ_DIR}" && PYTHONPATH="${PYTHONPATH}" ${VENV}/bin/python -m analysis.report --matrix config/test-matrix.toml --illustrative

clean: clean-20square
.PHONY: clean-20square
clean-20square:
	-${RM} ${STATIC_OK}
	-${RM} ${OBJS:.o=.d} ${OBJS:.o=.o.args}
	-${RM} -r ${TEST_DIR}
