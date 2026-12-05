########################################################################
# Benchmark_EWL_MPC5744P
#
# Times the math functions of the EWL C library (e200_ewl2) on the
# DEVKIT-MPC5744P, each with the fp and with the soft library of the e200z4,
# and writes the results to the serial port. See description.txt.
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

# The program itself links no C library: it has its own output functions,
# and the two EWL libraries are linked into the kernels below. The compiler's
# library is libgcc (GCC) or compiler-rt (clang).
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
# Kernels: one source, compiled and linked once per EWL library
########################################################################

# ewl/kern_ewl.c is compiled hard-float and soft-float. Each object is then
# linked (ld -r) with the EWL library of that float model into one
# relocatable object, ewl/ewl_fp.o and ewl/ewl_soft.o:
#   fp    ${EWL_LIB_ROOT}/${CPU}/fp
#   soft  ${EWL_LIB_ROOT}/${CPU}
# make/include.mk sets EWL_LIB_ROOT, and builds the libraries there when the
# EWL is the submodule's.
# In it every symbol but the kernels (kern_*) is made local, so the two
# copies of sinf(), __kernel_sinf() ... do not clash in the program. What stays
# undefined is the compiler's library (__mulsf3, _savegpr_14 ...) and the
# operands of src/bench_data.c, which the link of the program resolves.
EWL_SRC      := ${PROJ_DIR}/ewl/kern_ewl.c
EWL_DIR_fp   := ${EWL_LIB_ROOT}/${CPU}/fp
EWL_DIR_soft := ${EWL_LIB_ROOT}/${CPU}
# The libraries of ewl_c9x_noio.specs: C99 library and math library
EWL_BENCH_LIBS := libm.a libc99.a

KERN_OBJS := ${PROJ_DIR}/ewl/kern_ewl_fp.o ${PROJ_DIR}/ewl/kern_ewl_soft.o
EWL_OBJS  := ${PROJ_DIR}/ewl/ewl_fp.o ${PROJ_DIR}/ewl/ewl_soft.o

# The later -m option wins over the -mhard-float of C_FLAGS. -fno-builtin:
# every math function is a call to the library.
${PROJ_DIR}/ewl/kern_ewl_fp.o:   KERN_FLAGS := -mhard-float -DKERN_IMPL=fp
${PROJ_DIR}/ewl/kern_ewl_soft.o: KERN_FLAGS := -msoft-float -DKERN_IMPL=soft
ifeq (${TOOLCHAIN},llvm)
# The soft-float object needs no soft-float compiler-rt (both float models
# pass float in general-purpose registers), so clang need not look for one
${PROJ_DIR}/ewl/kern_ewl_soft.o: KERN_FLAGS += -Wno-missing-multilib
endif

${KERN_OBJS}: ${EWL_SRC}
	${file >$@.args} ${foreach O,${C_FLAGS},${file >>$@.args,${O}}}
	${CC_ENV} ${CC} -MMD -MP -MF"${@:%.o=%.d}" -MT"${@}" -o "$@" -c "$<" @$@.args -fno-builtin ${KERN_FLAGS}

# The common symbols of the library (errno) stay global: a partial link
# gives them no place yet, and a local symbol without a place cannot be
# linked. The program so has one errno, which both libraries write.
EWL_COMMONS = $$(${NM} "${@:%.o=%.partial.o}" | awk '$$2 == "C" { print "--keep-global-symbol=" $$3 }')

${PROJ_DIR}/ewl/ewl_fp.o:   ${addprefix ${EWL_DIR_fp}/,${EWL_BENCH_LIBS}}
${PROJ_DIR}/ewl/ewl_soft.o: ${addprefix ${EWL_DIR_soft}/,${EWL_BENCH_LIBS}}
${PROJ_DIR}/ewl/ewl_%.o: ${PROJ_DIR}/ewl/kern_ewl_%.o
	${LD} -r -o "${@:%.o=%.partial.o}" "$<" --start-group ${addprefix ${EWL_DIR_$*}/,${EWL_BENCH_LIBS}} --end-group
	${OBJCOPY} --wildcard --keep-global-symbol='kern_*' ${EWL_COMMONS} "${@:%.o=%.partial.o}" "$@"

OBJS += ${EWL_OBJS}
${ELF}: ${EWL_OBJS}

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
${OBJS} ${KERN_OBJS}: ${VARIANT_FILE}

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
	-${RM} ${KERN_OBJS} ${KERN_OBJS:.o=.d} ${KERN_OBJS:.o=.o.args}
	-${RM} ${EWL_OBJS:.o=.partial.o}
	-${RM} "${VARIANT_FILE}"
	-${RM} -r "${TOOLCHAINS_DIR}"
