########################################################################
# TickBench
#
# One workload of four periodic FreeRTOS tasks (3000, 1024, 128, 100 Hz),
# released five ways: 1 kHz tick, 10 kHz tick, tickless idle, deadline
# timer, and deadline timer with tickless idle. See README.md.
#
# Reused, not copied: the FreeRTOS V11.2.0 kernel and MPC5744P port, the
# board headers and the start-up sources of ../Hello_World_FreeRTOS. This
# project has its own FreeRTOSConfig.h (include/, searched first) and INTC
# vector table (src/), and no heap file.
#
#   make                      - Build VARIANT (default tick1k)
#   make VARIANT=tickless     - tick1k tick10k idle1k timer1k tickless
#   make bench-build          - Build all five into bench/
#   make bench                - Build all five, run each on e200-rs, write
#                               bench/results.json and bench/results.md
#   make sil-test             - The same runs, checked by pytest
#   make mypy                 - Type-check tools/ and tests/
#   make clean                - Remove build artifacts (bench/ too)
#   make flash                - Flash VARIANT to the board (opensda)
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

# Variant: its number for bench.h
VARIANTS := tick1k tick10k idle1k timer1k tickless
VARIANT  ?= tick1k
VARIANT_NUMBER_tick1k   := 1
VARIANT_NUMBER_tick10k  := 2
VARIANT_NUMBER_idle1k   := 3
VARIANT_NUMBER_timer1k  := 4
VARIANT_NUMBER_tickless := 5
VARIANT_NUMBER := ${VARIANT_NUMBER_${VARIANT}}
ifeq (${VARIANT_NUMBER},)
${error VARIANT must be one of ${VARIANTS}, not '${VARIANT}'}
endif
SYMBOLS := BENCH_VARIANT=${VARIANT_NUMBER}

# Include the main build system
include ${E200MK_DIR}/make/include.mk

# Rebuild every object when the variant changes: the file is rewritten
# (and so newer) only then
VARIANT_FILE := .bench-variant
VARIANT_SET  := ${shell [ "$$(cat ${VARIANT_FILE} 2>/dev/null)" = "${VARIANT}" ] || echo "${VARIANT}" > ${VARIANT_FILE}}
${OBJS}: ${VARIANT_FILE}

########################################################################
# Static allocation check
########################################################################

STATIC_OK := ${BIN_ROOT}.static-ok
FORBIDDEN := malloc calloc realloc free pvPortMalloc vPortFree

all: ${STATIC_OK}

${STATIC_OK}: ${ELF}
	@found=$$(${NM} "${ELF}" | awk '{ print $$NF }' | grep -x -E '${subst ${space},|,${FORBIDDEN}}' || true); \
	if [ -n "$${found}" ]; then \
		echo "error: dynamic allocation linked into ${ELF}: $${found}" >&2; exit 1; \
	fi
	@echo "static allocation: no ${FORBIDDEN} in ${ELF} (${VARIANT})"
	@touch "$@"

empty :=
space := ${empty} ${empty}

########################################################################
# Benchmark on e200-rs: needs e200-sim (github.com/dapperfu/e200-emu-rs)
# in PATH, or E200_SIM=/path/to/e200-sim
########################################################################

PYTHON3   ?= python3
VENV      := venv_TickBench
BENCH_DIR := bench
BENCH_ENV := TB_BENCH_DIR="${PROJ_DIR}/${BENCH_DIR}" TB_NM="${NM}"

${VENV}:
	${PYTHON3} -m venv "$@"

${VENV}/.installed: ${VENV} requirements.txt
	${VENV}/bin/pip install -q -r requirements.txt
	@touch "$@"

.PHONY: bench-build bench sil-test mypy clean-bench

# Each variant is a clean build of its own
bench-build:
	@mkdir -p ${BENCH_DIR}
	@for v in ${VARIANTS}; do \
		${MAKE} --no-print-directory VARIANT=$$v all || exit 1; \
		cp "${ELF}" "${BENCH_DIR}/${BIN_ROOT}-$$v.elf"; \
	done

bench: bench-build ${VENV}/.installed
	${BENCH_ENV} ${VENV}/bin/python tools/bench_sil.py

sil-test: bench-build ${VENV}/.installed
	${BENCH_ENV} ${VENV}/bin/pytest -v tests/test_bench.py

mypy: ${VENV}/.installed
	MYPYPATH=${E200MK_DIR}/tests ${VENV}/bin/mypy --strict tools tests

clean: clean-bench
clean-bench:
	-${RM} -r ${BENCH_DIR} ${VARIANT_FILE} ${STATIC_OK}
