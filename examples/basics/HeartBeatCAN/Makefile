########################################################################
# HeartBeatCAN
#
# Four little-endian FlexCAN heartbeats, a raised-cosine LED breath, and
# a fully tickless FreeRTOS scheduler on STM_0. The shared FreeRTOS tree
# is not modified. This directory has its own tasks.c and port.c.
#
#   make                  - LLVM build, then the static-allocation check
#   make TOOLCHAIN=gcc    - GCC build (clean when switching toolchains)
#   make unit-test        - Host tests
#   make dbc-test         - HeartBeatCAN.dbc shape
#   make tool-test        - validate_heartbeat.py on a synthetic log
#   make sil-test         - CAN counters and LED carrier on e200-rs
#   make check            - unit-test, dbc-test, tool-test, sil-test
########################################################################

MCU := MPC5744P
E200MK_DIR := ../../..
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

BASE_DIR          := ${realpath ${PROJ_DIR}/../Hello_World_FreeRTOS}
FREERTOS_DIR      := ${BASE_DIR}/FreeRTOS
FREERTOS_PORT_DIR := ${FREERTOS_DIR}/portable/GCC/MPC5744P

# Forked kernel and port. No heap file.
SRC_C := ${PROJ_DIR}/FreeRTOS/tasks.c
SRC_C += ${PROJ_DIR}/port/port.c
SRC_C += ${PROJ_DIR}/port/freertos_tickless.c
SRC_C += ${PROJ_DIR}/port/tickless_time.c
SRC_C += ${PROJ_DIR}/drivers/stm.c
SRC_C += ${PROJ_DIR}/drivers/flexcan.c
SRC_C += ${PROJ_DIR}/drivers/adc.c
SRC_C += ${PROJ_DIR}/drivers/etimer_pwm.c
SRC_C += ${FREERTOS_DIR}/queue.c
SRC_C += ${FREERTOS_DIR}/list.c
SRC_C += ${BASE_DIR}/src/Vector.c
SRC_C += ${BASE_DIR}/src/flashrchw.c
SRC_C += ${BASE_DIR}/src/MPC57xx__Interrupt_Init.c
SRC_C += ${BASE_DIR}/src/mode_entry.c

SRC_S := ${PROJ_DIR}/port/wait.S
SRC_S += ${FREERTOS_PORT_DIR}/portasm.S

INCLUDE := ${PROJ_DIR}/include
INCLUDE += ${PROJ_DIR}/drivers
INCLUDE += ${PROJ_DIR}/port
INCLUDE += ${FREERTOS_DIR}/include
INCLUDE += ${FREERTOS_PORT_DIR}
INCLUDE += ${BASE_DIR}/include

include ${E200MK_DIR}/make/include.mk

########################################################################
# Static allocation. The link fails when an allocator is in the image.
########################################################################

FORBIDDEN := malloc calloc realloc free pvPortMalloc vPortFree
STATIC_OK := ${BIN_ROOT}.static-ok

all: ${STATIC_OK}

${STATIC_OK}: ${ELF}
	@found=$$(${NM} "${ELF}" | awk '{ print $$NF }' | grep -x -E 'malloc|calloc|realloc|free|pvPortMalloc|vPortFree' || true); \
	if [ -n "$${found}" ]; then \
		echo "error: dynamic allocation linked into ${ELF}: $${found}" >&2; exit 1; \
	fi
	@if grep -q -E 'heap_[1-5]\.o' "${BIN_ROOT}.map"; then \
		echo "error: a FreeRTOS heap is linked into ${ELF}" >&2; exit 1; \
	fi
	@echo "static allocation: no allocator and no FreeRTOS heap in ${ELF}"
	@touch "$@"

########################################################################
# Host tests, the log tool, and the test on e200-rs, which needs e200-sim
# (github.com/dapperfu/e200-emu-rs) in PATH or in E200_SIM.
########################################################################

HOST_CC ?= cc
TEST_DIR := tests/build
TEST_CFLAGS := -std=c89 -Wall -Wextra -Werror -pedantic -Iinclude
PYTHON3 ?= python3

${TEST_DIR}:
	mkdir -p "$@"

${TEST_DIR}/test_timebase: tests/test_timebase.c port/tickless_time.c include/tickless_time.h | ${TEST_DIR}
	${HOST_CC} ${TEST_CFLAGS} -o "$@" tests/test_timebase.c port/tickless_time.c

${TEST_DIR}/test_heartbeat: tests/test_heartbeat.c src/heartbeat_logic.c include/heartbeat.h | ${TEST_DIR}
	${HOST_CC} ${TEST_CFLAGS} -o "$@" tests/test_heartbeat.c src/heartbeat_logic.c

${TEST_DIR}/test_led: tests/test_led.c src/led_envelope.c port/tickless_time.c include/led_breathing.h | ${TEST_DIR}
	${HOST_CC} ${TEST_CFLAGS} -o "$@" tests/test_led.c src/led_envelope.c port/tickless_time.c

${TEST_DIR}/test_diag: tests/test_diag.c src/diagnostics.c port/tickless_time.c include/diagnostics.h | ${TEST_DIR}
	${HOST_CC} ${TEST_CFLAGS} -o "$@" tests/test_diag.c src/diagnostics.c port/tickless_time.c

.PHONY: unit-test dbc-test tool-test sil-test check
unit-test: ${TEST_DIR}/test_timebase ${TEST_DIR}/test_heartbeat ${TEST_DIR}/test_led ${TEST_DIR}/test_diag
	${TEST_DIR}/test_timebase
	${TEST_DIR}/test_heartbeat
	${TEST_DIR}/test_led
	${TEST_DIR}/test_diag

dbc-test:
	${PYTHON3} tools/check_dbc.py HeartBeatCAN.dbc

tool-test:
	${PYTHON3} tools/validate_heartbeat.py tests/fixtures/good.log
	${PYTHON3} tools/validate_heartbeat.py tests/fixtures/bad_endian.log; \
	status=$$?; \
	if [ "$$status" -eq 0 ]; then \
		echo "error: bad endian log was accepted" >&2; exit 1; \
	fi

sil-test: ${ELF}
	${PYTHON3} tests/sil_test.py "${ELF}"

check: unit-test dbc-test tool-test sil-test
