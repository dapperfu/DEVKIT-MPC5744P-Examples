########################################################################
# Heartbeats-cursor
#
# Statically allocated FreeRTOS. No heap_*.c is on the link line.
#
#   make                  - clang, then the allocator and RAM checks
#   make TOOLCHAIN=gcc    - NXP GCC
#   make host-test        - codec, rollover and DBC decode
#   make qemu-test        - QEMU CAN, rollover, fault and LED checks
#   make clean
#   make flash
########################################################################

MCU := MPC5744P
E200MK_DIR := ../../..
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

FREERTOS_DIR      := ${PROJ_DIR}/FreeRTOS
FREERTOS_PORT_DIR := ${FREERTOS_DIR}/portable/GCC/MPC5744P

SRC_C := ${FREERTOS_DIR}/tasks.c
SRC_C += ${FREERTOS_DIR}/queue.c
SRC_C += ${FREERTOS_DIR}/list.c
SRC_C += ${FREERTOS_PORT_DIR}/port.c
SRC_S := ${FREERTOS_PORT_DIR}/portasm.S

INCLUDE := ${FREERTOS_DIR}/include
INCLUDE += ${FREERTOS_PORT_DIR}

include ${E200MK_DIR}/make/include.mk

VENV := ${PROJ_DIR}/venv_Heartbeats-cursor
PYTHON := ${VENV}/bin/python
RAM_REPORT := ${PROJ_DIR}/heartbeats-ram.txt

${PYTHON}:
	python3 -m venv "${VENV}"

.PHONY: static-alloc-check ram-report
static-alloc-check: ${ELF} ${PYTHON}
	"${PYTHON}" "${PROJ_DIR}/scripts/check_static_alloc.py" "${NM}" "${ELF}"

ram-report: ${ELF} ${PYTHON}
	"${PYTHON}" "${PROJ_DIR}/scripts/ram_report.py" "${NM}" "${SIZE}" "${ELF}" "${BIN_ROOT}.map" "${RAM_REPORT}"

all: static-alloc-check ram-report

HOST_CC := gcc
HOST_CFLAGS := -std=c99 -Wall -Wextra -Werror -I"${PROJ_DIR}/include"
HOST_BUILD := ${PROJ_DIR}/host-build
REQ_STAMP := ${VENV}/.requirements

${REQ_STAMP}: ${PROJ_DIR}/requirements.txt ${PYTHON}
	"${VENV}/bin/pip" install -r "${PROJ_DIR}/requirements.txt"
	touch "${REQ_STAMP}"

.PHONY: host-test
host-test: ${REQ_STAMP}
	mkdir -p "${HOST_BUILD}"
	${HOST_CC} ${HOST_CFLAGS} -o "${HOST_BUILD}/test_counters" \
		"${PROJ_DIR}/tests/test_counters.c" "${PROJ_DIR}/src/heartbeat_codec.c"
	"${HOST_BUILD}/test_counters"
	${HOST_CC} ${HOST_CFLAGS} -o "${HOST_BUILD}/test_serialization" \
		"${PROJ_DIR}/tests/test_serialization.c" "${PROJ_DIR}/src/heartbeat_codec.c"
	"${HOST_BUILD}/test_serialization"
	"${VENV}/bin/mypy" "${PROJ_DIR}/tests" "${PROJ_DIR}/scripts"
	"${VENV}/bin/pytest" -q -p no:cacheprovider --noconftest \
		"${PROJ_DIR}/tests/test_dbc.py"

QEMU ?= /opt/e200-toolchain/bin/qemu-system-ppc
.PHONY: qemu-test
qemu-test: ${ELF} ${REQ_STAMP}
	unshare -Urn env HB_NS=1 QEMU="${QEMU}" NM="${NM}" ELF="${ELF}" \
		"${PYTHON}" -m pytest -q -p no:cacheprovider \
		"${PROJ_DIR}/tests/test_heartbeats.py" \
		"${PROJ_DIR}/tests/test_led_timing.py"
