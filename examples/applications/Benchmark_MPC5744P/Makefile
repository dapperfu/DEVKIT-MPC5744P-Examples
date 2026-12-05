########################################################################
# Benchmark_MPC5744P
#
# Times integer and floating-point operations on the DEVKIT-MPC5744P and
# writes the results to the serial port. See description.txt.
#
#   make                  - build with clang, ld.lld and compiler-rt
#                           (TOOLCHAIN=llvm, the default)
#   make TOOLCHAIN=gcc    - build with NXP GCC
#   make toolchains       - build with both, into toolchains/gcc.elf and
#                           toolchains/llvm.elf (and .s19)
#   make OPT=s            - optimisation level: 0, 1, 2 (default), 3 or s
#   make TARGET_MS=250    - time of the fastest implementation of each
#                           operation, in ms (default 1000)
#   make clean            - Remove build artifacts
#   make flash            - Flash to board (requires opensda_flasher)
#
# Changing TOOLCHAIN, OPT or TARGET_MS rebuilds everything: no make clean
# is needed between builds.
########################################################################

# Target microcontroller model
MCU := MPC5744P

# Path to the repository root directory
E200MK_DIR := ../../..

# This directory, as include.mk works it out
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

########################################################################
# Build variant
########################################################################

TOOLCHAIN ?= llvm
OPT       ?= 2
TARGET_MS ?= 1000

C_FLAGS := -O${OPT}
# Warnings beyond -Wall, as a first check of the MISRA C rules a compiler
# can see (conversions, prototypes, shadowing, qualifiers)
C_FLAGS += -Wextra -pedantic -Wconversion -Wsign-conversion -Wshadow
C_FLAGS += -Wstrict-prototypes -Wmissing-prototypes -Wcast-qual
ifeq (${TOOLCHAIN},llvm)
# The EWL headers have Latin-1 comments, which clang -pedantic reports
C_FLAGS += -Wno-invalid-utf8
endif

SYMBOLS := BENCH_TARGET_MS=${TARGET_MS}UL
SYMBOLS += BENCH_OPT_NAME='"O${OPT}"'
SYMBOLS += BENCH_TOOLCHAIN_NAME='"${TOOLCHAIN}"'

# No C library: the benchmark has its own output functions. The library
# calls of the soft kernels come from libgcc (GCC) or compiler-rt (clang).
# GCC:   bench.specs is the EWL specs file with libgcc only.
# clang: has no specs files; EWL_PREFIX and EWL_LIBS say what bench.specs does.
SPECS      := ${PROJ_DIR}/bench.specs
EWL_PREFIX := lib_c99.prefix
EWL_LIBS   :=

# Assembly: MSR[SPE] and the boot header
SRC_S := ${PROJ_DIR}/asm/cpu.S
SRC_S += ${PROJ_DIR}/asm/boot_header.S

# Include the main build system
include ${E200MK_DIR}/make/include.mk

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
ifeq (${TOOLCHAIN},llvm)
# The soft-float object links against the hard-float compiler-rt of the
# program (both pass float in general-purpose registers), so clang need not
# look for a soft-float library set
${F32_SOFT}: F32_FLAGS += -Wno-missing-multilib
endif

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
VARIANT       := TOOLCHAIN=${TOOLCHAIN} OPT=${OPT} TARGET_MS=${TARGET_MS}
VARIANT_FILE  := ${PROJ_DIR}/.variant
ifeq "${filter clean list,${MAKECMDGOALS}}" ""
ifneq (${shell cat "${VARIANT_FILE}" 2>/dev/null},${VARIANT})
${shell echo "${VARIANT}" > "${VARIANT_FILE}"}
endif
endif
${OBJS}: ${VARIANT_FILE}

########################################################################
# Both toolchains
########################################################################

# toolchains/gcc.elf and toolchains/llvm.elf (and .s19): the same sources
# and options, for flashing one after the other and comparing the tables.
TOOLCHAINS_DIR := ${PROJ_DIR}/toolchains

# The ELF is removed first so that each build is linked anew: a CMake
# build writes the same ELF, which would otherwise count as up to date.
define BUILD_TOOLCHAIN
	-${RM} ${ELF}
	${MAKE} TOOLCHAIN=${1} all
	cp ${ELF} "${TOOLCHAINS_DIR}/${1}.elf"
	cp ${S19} "${TOOLCHAINS_DIR}/${1}.s19"
endef

.PHONY: toolchains
toolchains:
	mkdir -p "${TOOLCHAINS_DIR}"
	${call BUILD_TOOLCHAIN,gcc}
	${call BUILD_TOOLCHAIN,llvm}

clean: clean-bench
.PHONY: clean-bench
clean-bench:
	-${RM} ${OBJS:.o=.d} ${OBJS:.o=.o.args}
	-${RM} "${VARIANT_FILE}"
	-${RM} -r "${TOOLCHAINS_DIR}"
