########################################################################
# Benchmark_MPC5744P
#
# Times integer and floating-point operations and writes the results to the
# serial port. See description.txt.
#
#   make                  - VLE code, as the DEVKIT-MPC5744P runs it
#   make VLE=0            - Book E code (not for the MPC5744P, see below)
#   make SPE=1            - add the SPE vector kernels (not for the MPC5744P)
#   make OPT=s            - optimisation level: 0, 1, 2 (default), 3 or s
#   make TARGET_MS=250    - time of the fastest implementation of each
#                           operation, in ms (default 1000)
#   make variants         - build all four of VLE=0/1 x SPE=0/1 into variants/
#   make qemu-test        - run the build in QEMU and check its output
#   make clean            - Remove build artifacts
#   make flash            - Flash to board (requires opensda_flasher)
#
# Changing VLE, SPE, OPT or TARGET_MS rebuilds everything: no make clean
# is needed between variants.
#
# The MPC5744P core (e200z4251n3) runs VLE code only and has no SPE, so
# only VLE=1 SPE=0 runs on the board. The other variants run on an e200 core
# with Book E and SPE, such as the e200z446n3 model of the QEMU e200 fork.
#
# GCC only: the kernels rely on NXP GCC's -mhard-float / -msoft-float pair
# and its libgcc.
########################################################################

# Target microcontroller model
MCU := MPC5744P

# Path to DEVKIT-Makefile root directory
E200MK_DIR := ../../..

# This directory, as include.mk works it out
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

########################################################################
# Build variant
########################################################################

VLE       ?= 1
SPE       ?= 0
OPT       ?= 2
TARGET_MS ?= 1000

ifeq "${filter ${VLE},0 1}" ""
${error VLE must be 0 or 1, not '${VLE}'}
endif
ifeq "${filter ${SPE},0 1}" ""
${error SPE must be 0 or 1, not '${SPE}'}
endif
ifneq (${TOOLCHAIN},)
ifneq (${TOOLCHAIN},gcc)
${error Benchmark_MPC5744P builds with TOOLCHAIN=gcc only}
endif
endif

# Machine options: those of MPC5744P.mk, with VLE or Book E encoding
MACH_OPTS := cpu=e200z4 big-endian regnames hard-float
ifeq (${VLE},1)
MACH_OPTS += vle
else
MACH_OPTS += no-vle
# Book E start-up code in place of the board's VLE start-up code
STARTUP_S := ${PROJ_DIR}/asm/startup_booke.S
endif

C_FLAGS := -O${OPT}
# Warnings beyond -Wall, as a first check of the MISRA C rules a compiler
# can see (conversions, prototypes, shadowing, qualifiers)
C_FLAGS += -Wextra -pedantic -Wconversion -Wsign-conversion -Wshadow
C_FLAGS += -Wstrict-prototypes -Wmissing-prototypes -Wcast-qual

SYMBOLS := BENCH_VLE=${VLE}
SYMBOLS += BENCH_SPE=${SPE}
SYMBOLS += BENCH_TARGET_MS=${TARGET_MS}UL
SYMBOLS += BENCH_OPT_NAME='"O${OPT}"'

# No C library: the benchmark has its own output functions, and the EWL has
# no Book E libraries. bench.specs is the EWL specs file with libgcc only.
SPECS := ${PROJ_DIR}/bench.specs

# Assembly: MSR[SPE], the boot header, and the SPE kernels
SRC_S := ${PROJ_DIR}/asm/cpu.S
SRC_S += ${PROJ_DIR}/asm/boot_header.S
ifeq (${SPE},1)
SRC_S += ${PROJ_DIR}/asm/kern_spe.S
endif

# Include the main build system
include ${E200MK_DIR}/include.mk

########################################################################
# Single-precision kernels: one source, compiled hard-float and soft-float
########################################################################

F32_SRC  := ${PROJ_DIR}/fp/kern_f32.c
F32_HARD := ${PROJ_DIR}/fp/kern_f32_hard.o
F32_SOFT := ${PROJ_DIR}/fp/kern_f32_soft.o
F32_OBJS := ${F32_HARD} ${F32_SOFT}

# The later -m option wins over the -mhard-float of C_FLAGS
${F32_HARD}: F32_FLAGS := -mhard-float -DKERN_F32_HARD
${F32_SOFT}: F32_FLAGS := -msoft-float -DKERN_F32_SOFT

${F32_OBJS}: ${F32_SRC}
	${file >$@.args} ${foreach O,${C_FLAGS},${file >>$@.args,${O}}}
	${CC_ENV} ${CC} -MMD -MP -MF"${@:%.o=%.d}" -MT"${@}" -o "$@" -c "$<" @$@.args ${F32_FLAGS}

OBJS += ${F32_OBJS}
${ELF}: ${F32_OBJS}

########################################################################
# Rebuild when the variant changes
########################################################################

# .variant holds the variant of the objects in this directory. It is
# rewritten, and so every object rebuilt, when the variant asked for differs.
VARIANT       := VLE=${VLE} SPE=${SPE} OPT=${OPT} TARGET_MS=${TARGET_MS}
VARIANT_FILE  := ${PROJ_DIR}/.variant
ifeq "${filter clean,${MAKECMDGOALS}}" ""
ifneq (${shell cat "${VARIANT_FILE}" 2>/dev/null},${VARIANT})
${shell echo "${VARIANT}" > "${VARIANT_FILE}"}
endif
endif
${OBJS}: ${VARIANT_FILE}

########################################################################
# All variants
########################################################################

# variants/<name>.elf and .s19 for VLE and Book E, without and with SPE
VARIANT_DIR := ${PROJ_DIR}/variants

# The ELF is removed first so that each variant is linked anew: a CMake
# build writes the same ELF, which would otherwise count as up to date.
define BUILD_VARIANT
	-${RM} ${ELF}
	${MAKE} VLE=${1} SPE=${2} all
	cp ${ELF} "${VARIANT_DIR}/${3}.elf"
	cp ${S19} "${VARIANT_DIR}/${3}.s19"
endef

.PHONY: variants
variants:
	mkdir -p "${VARIANT_DIR}"
	${call BUILD_VARIANT,1,0,vle}
	${call BUILD_VARIANT,0,0,booke}
	${call BUILD_VARIANT,1,1,vle_spe}
	${call BUILD_VARIANT,0,1,booke_spe}

########################################################################
# QEMU
########################################################################

# Run the build in QEMU and check its output. Needs the e200 QEMU fork (see
# qemu_test.py): make qemu-test QEMU=/path/to/qemu-system-ppc
# The default core runs VLE=1 SPE=0 only; the other variants get a core with
# Book E and SPE.
QEMU ?= qemu-system-ppc
ifeq (${VLE}${SPE},10)
QEMU_CPU ?= e200z4251n3
else
QEMU_CPU ?= e200z446n3
endif

.PHONY: qemu-test
qemu-test: ${ELF}
	./qemu_test.py --qemu "${QEMU}" --cpu ${QEMU_CPU} "${ELF}"

clean: clean-bench
.PHONY: clean-bench
clean-bench:
	-${RM} ${OBJS:.o=.d} ${OBJS:.o=.o.args}
	-${RM} "${VARIANT_FILE}"
	-${RM} -r "${VARIANT_DIR}"
