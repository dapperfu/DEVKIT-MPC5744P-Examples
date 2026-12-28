##########
# DEVKIT-MPC5744P-Examples
# Main Makefile for NXP's DEVKIT-MPC5744P development board
#
# This is the primary Makefile included by project Makefiles. It handles:
# - Directory detection and path resolution
# - Toolchain detection and validation
# - Compiler and linker tool setup
# - Source file discovery
# - Build target definitions (ELF, HEX, BIN, S19)
# - Compilation rules for C and assembly files
#
# Usage:
#   In your project Makefile, set MCU and E200MK_DIR, then include this file:
#     MCU := MPC5744P
#     E200MK_DIR := ../../..
#     include ${E200MK_DIR}/make/include.mk
#
# Environment Variables:
#   TOOLCHAIN         - llvm (clang, ld.lld and compiler-rt with e200 and VLE
#                       support, the default) or gcc (NXP powerpc-eabivle GCC)
#   VLE_TOOLCHAIN_DIR - Path to PowerPC EABIVLE GCC toolchain (auto-detected if not set)
#   LLVM_TOOLCHAIN_DIR - Path to the LLVM toolchain, the directory holding
#                       bin/powerpc-unknown-eabi-clang and the other
#                       powerpc-unknown-eabi- tools (defaults to
#                       /opt/e200-toolchain, then the
#                       powerpc-unknown-eabi-clang in PATH). On Windows the
#                       default is C:/e200-toolchain, and the tools may have
#                       their plain names (bin/clang.exe)
#   VLE_EWL_DIR       - Path to a built Embedded Wrapper Library. When not set,
#                       the EWL is built from the e200_ewl2 submodule
#                       (third_party/e200_ewl2) into build/e200_ewl2
#   RAM               - If set, use RAM linker script instead of flash
#   SYSROOT           - System root directory (defaults to ${VLE_EWL_DIR})
#   SPECS             - Specs file for linker (defaults to ewl_c9x_noio.specs)
#   WARNINGS          - Compiler warning level (defaults to all)
#   DEBUG_LVL         - Debug level 1-3 (defaults to 3)
#
# Build Targets:
#   all    - Build all output formats (ELF, HEX, BIN, S19)
#   elf    - Build ELF file only
#   hex    - Build Intel HEX file only
#   bin    - Build binary file only
#   s19    - Build Motorola S19 file only
#   flash  - Flash HEX file to board (requires opensda; OPENSDA=/path/to/opensda)
#   clean  - Remove all build artifacts
#   list   - Print the project directory (used by the directory Makefiles)
##########

# Use bash for better variable expansion in recipes
SHELL := /bin/bash

########################################################################
# Directory Detection
########################################################################

# Determine the Project's Directory
# Automatically detects the directory containing the project's Makefile
ifndef PROJ_DIR
	PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}
endif

# Determine the repository root directory
# This is the parent of make/, the directory containing include.mk; it locates
# the board configs (make/), board files (platform/) and third_party/
ifndef E200MK_DIR
	E200MK_DIR := ${realpath ${dir ${realpath ${lastword ${MAKEFILE_LIST}}}}/..}
endif

########################################################################
# Board Configuration
########################################################################

# Include board-specific configuration (e.g., MPC5744P.mk)
# Board configs define CPU, compiler flags, linker scripts, startup code
include ${E200MK_DIR}/make/${MCU}.mk
include ${E200MK_DIR}/make/common.mk

########################################################################
# Toolchain Selection
########################################################################

# llvm: clang, ld.lld and compiler-rt built with e200 and VLE support (default)
# gcc: NXP powerpc-eabivle GCC 4.9
ifndef TOOLCHAIN
	TOOLCHAIN := llvm
endif
TOOLCHAIN_VALID := ${filter ${TOOLCHAIN},gcc llvm}
ifeq (${TOOLCHAIN_VALID},)
${error TOOLCHAIN must be gcc or llvm, not '${TOOLCHAIN}'}
endif

########################################################################
# Toolchain Detection and Validation
########################################################################

# Skip toolchain validation for clean target (allows cleaning without toolchain)
SKIP_TOOLCHAIN_CHECK := ${filter clean list,${MAKECMDGOALS}}
ifeq (${SKIP_TOOLCHAIN_CHECK},)
	ifeq (${TOOLCHAIN},gcc)
	# Determine the GCC toolchain directory
	ifndef VLE_TOOLCHAIN_DIR
		# Check if toolchain is in PATH
		GCC_IN_PATH := ${shell which powerpc-eabivle-gcc 2>/dev/null}
		ifneq (${GCC_IN_PATH},)
			# Extract directory from full path (remove /bin/powerpc-eabivle-gcc)
			VLE_TOOLCHAIN_DIR := ${shell dirname "$$(dirname "${GCC_IN_PATH}")" 2>/dev/null}
		else
			# Try default locations
			TOOLCHAIN_DEFAULT1 := /usr/local/s32ds-power-linux/powerpc-eabivle-4_9
			TOOLCHAIN_DEFAULT2 := ${E200MK_DIR}/third_party/powerpc-eabivle-4_9
			TOOLCHAIN_DEFAULT3 := /usr/local/gcc-4.9.4-vle
			TOOLCHAIN_CHECK1 := ${wildcard ${TOOLCHAIN_DEFAULT1}/bin/powerpc-eabivle-gcc}
			TOOLCHAIN_CHECK2 := ${wildcard ${TOOLCHAIN_DEFAULT2}/bin/powerpc-eabivle-gcc}
			TOOLCHAIN_CHECK3 := ${wildcard ${TOOLCHAIN_DEFAULT3}/bin/powerpc-eabivle-gcc}
			ifeq (${TOOLCHAIN_CHECK1},)
				ifeq (${TOOLCHAIN_CHECK2},)
					ifeq (${TOOLCHAIN_CHECK3},)
${error Toolchain not found. Please set VLE_TOOLCHAIN_DIR environment variable or add powerpc-eabivle-gcc to PATH}
					else
						VLE_TOOLCHAIN_DIR := ${TOOLCHAIN_DEFAULT3}
					endif
				else
					VLE_TOOLCHAIN_DIR := ${TOOLCHAIN_DEFAULT2}
				endif
			else
				VLE_TOOLCHAIN_DIR := ${TOOLCHAIN_DEFAULT1}
			endif
		endif
	endif

	# Validate toolchain directory exists before resolving path
	TOOLCHAIN_CHECK := ${wildcard ${VLE_TOOLCHAIN_DIR}/bin/powerpc-eabivle-gcc}
	ifeq (${TOOLCHAIN_CHECK},)
${error VLE_TOOLCHAIN_DIR not found: ${VLE_TOOLCHAIN_DIR}. Please install the toolchain or set VLE_TOOLCHAIN_DIR environment variable}
	endif
	VLE_TOOLCHAIN_DIR := ${realpath ${VLE_TOOLCHAIN_DIR}}

	# Get current PATH from environment as a Make variable
	# Use ${PATH} which Make reads from environment, fallback to empty if not set
	ORIGINAL_PATH := ${or ${PATH},}
	# Create full PATH with toolchain bin prepended
	TOOLCHAIN_PATH := ${VLE_TOOLCHAIN_DIR}/bin:${ORIGINAL_PATH}
	# Export so it's available to recipes
	export PATH := ${TOOLCHAIN_PATH}
	else
	# The tools go by their target triplet names. A plain clang is not
	# looked for in PATH: it is usually the host's compiler
	LLVM_CLANG := ${LLVM_TRIPLE}-clang

	# Determine the LLVM toolchain directory: the default location, then
	# the ${LLVM_CLANG} in PATH
	ifndef LLVM_TOOLCHAIN_DIR
		LLVM_DEFAULT := ${E200_TOOLCHAIN_DEFAULT}
		ifneq "${wildcard ${LLVM_DEFAULT}/bin/${call llvm_prefix,${LLVM_DEFAULT}}clang${EXE}}" ""
			LLVM_TOOLCHAIN_DIR := ${LLVM_DEFAULT}
		else
			CLANG_IN_PATH := ${shell which ${LLVM_CLANG} 2>/dev/null}
			ifeq (${CLANG_IN_PATH},)
${error LLVM toolchain not found in ${LLVM_DEFAULT}. Please set LLVM_TOOLCHAIN_DIR environment variable or add ${LLVM_CLANG} to PATH}
			endif
			# Extract directory from full path (remove /bin/${LLVM_CLANG})
			LLVM_TOOLCHAIN_DIR := ${shell dirname "$$(dirname "${CLANG_IN_PATH}")" 2>/dev/null}
		endif
	endif

	# A Windows path from the environment may have backslashes
	ifeq (${CURRENT_OS},WINDOWS)
		override LLVM_TOOLCHAIN_DIR := ${subst \,/,${LLVM_TOOLCHAIN_DIR}}
	endif
	LLVM_PREFIX := ${call llvm_prefix,${LLVM_TOOLCHAIN_DIR}}

	# Validate the LLVM tools exist before resolving path
	LLVM_TOOLS_CHECK := ${wildcard ${addsuffix ${EXE},${addprefix ${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_PREFIX},clang ld.lld llvm-objcopy}}}
	ifneq (${words ${LLVM_TOOLS_CHECK}},3)
${error LLVM_TOOLCHAIN_DIR=${LLVM_TOOLCHAIN_DIR} needs bin/${LLVM_PREFIX}clang${EXE}, bin/${LLVM_PREFIX}ld.lld${EXE} and bin/${LLVM_PREFIX}llvm-objcopy${EXE}. Please set LLVM_TOOLCHAIN_DIR environment variable}
	endif
	LLVM_TOOLCHAIN_DIR := ${realpath ${LLVM_TOOLCHAIN_DIR}}
	endif

	# The EWL: the built one VLE_EWL_DIR names, or else the sources in the
	# e200_ewl2 submodule, whose libraries make/ewl.mk builds (see EWL
	# Libraries below). Nowhere else is searched.
	ifndef VLE_EWL_DIR
		VLE_EWL_DIR := ${E200MK_DIR}/third_party/e200_ewl2
		EWL_FROM_SUBMODULE := 1
		ifeq (${wildcard ${VLE_EWL_DIR}/EWL_C/include},)
${error The e200_ewl2 submodule is not checked out. Run 'git submodule update --init third_party/e200_ewl2' in ${E200MK_DIR}, or set VLE_EWL_DIR to a built EWL}
		endif
	endif

	EWL_CHECK := ${wildcard ${VLE_EWL_DIR}}
	ifeq (${EWL_CHECK},)
${error VLE_EWL_DIR not found: ${VLE_EWL_DIR}}
	endif

	# Resolve paths
	VLE_EWL_DIR := ${realpath ${VLE_EWL_DIR}}
endif

########################################################################
# Compiler and Tool Setup
########################################################################

# Prefix for cross compiler
CROSS_PREFIX := powerpc-eabivle-

# clang takes the board config's LLVM_CPU in place of CPU when it models the
# exact core (e200z4251n3 for the MPC5744P). CPU stays the GCC name, which also
# names the EWL library directory.
ifeq (${TOOLCHAIN},llvm)
	ifdef LLVM_CPU
		MACH_OPTS := ${patsubst cpu=${CPU},cpu=${LLVM_CPU},${MACH_OPTS}}
	endif
endif

# Machine-specific options as compiler flags
MACH_FLAGS := ${foreach d,${MACH_OPTS},-m${d}}

# Standard compiler utils (only define if toolchain check was done)
# For clean target, use /bin/false to avoid errors when tools aren't needed
# CC_ENV prefixes compile and link commands; TOOLCHAIN_FLAGS starts every
# compiler command line
IS_CLEAN_TARGET := ${filter clean list,${MAKECMDGOALS}}
ifneq (${IS_CLEAN_TARGET},)
	CC      := /bin/false
	CXX     := /bin/false
	LD      := /bin/false
	OBJCOPY := /bin/false
	OBJDUMP := /bin/false
	SIZE    := /bin/false
	NM      := /bin/false
	CC_ENV  :=
	TOOLCHAIN_FLAGS :=
else ifeq (${TOOLCHAIN},gcc)
	# Full paths to cross-compilation tools
	CC      := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}gcc
	CXX     := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}g++
	LD      := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}ld
	OBJCOPY := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}objcopy
	OBJDUMP := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}objdump
	SIZE    := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}size
	NM      := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}nm
	# GCC finds cc1, as and ld through PATH and its binary search path (-B)
	CC_ENV  = PATH="${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin:${VLE_TOOLCHAIN_DIR}/bin:$$PATH"
	TOOLCHAIN_FLAGS := -B${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin
else
	# Full paths to the LLVM tools (clang assembles; ld.lld links)
	CC      := ${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_PREFIX}clang${EXE}
	CXX     := ${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_PREFIX}clang++${EXE}
	LD      := ${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_PREFIX}ld.lld${EXE}
	OBJCOPY := ${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_PREFIX}llvm-objcopy${EXE}
	OBJDUMP := ${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_PREFIX}llvm-objdump${EXE}
	SIZE    := ${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_PREFIX}llvm-size${EXE}
	NM      := ${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_PREFIX}llvm-nm${EXE}
	CC_ENV  :=
	TOOLCHAIN_FLAGS := --target=${LLVM_TRIPLE}

	# Check that this clang supports the CPU and machine options
	LLVM_PROBE := ${shell ${CC} ${TOOLCHAIN_FLAGS} ${MACH_FLAGS} -fsyntax-only -x c /dev/null >/dev/null 2>&1 || echo fail}
	ifneq (${LLVM_PROBE},)
${error ${CC} does not accept ${TOOLCHAIN_FLAGS} ${MACH_FLAGS}. Point LLVM_TOOLCHAIN_DIR at an LLVM build with e200 and VLE support}
	endif

	# compiler-rt builtins (in place of libgcc) for this CPU, VLE and float ABI
	LLVM_RTLIB := ${shell ${CC} ${TOOLCHAIN_FLAGS} ${MACH_FLAGS} -rtlib=compiler-rt -print-libgcc-file-name 2>/dev/null | tr '\\' '/'}
	ifeq (${wildcard ${LLVM_RTLIB}},)
${error compiler-rt builtins not found for ${TOOLCHAIN_FLAGS} ${MACH_FLAGS} (clang reports '${LLVM_RTLIB}'). Build compiler-rt for this target}
	endif
endif

########################################################################
# Output File Names
########################################################################

# Determine the root binary project name from project directory
# Output files use this as the base name
BIN_ROOT := ${notdir ${PROJ_DIR}}
ELF      := ${BIN_ROOT}.elf
HEX      := ${BIN_ROOT}.hex
BIN      := ${BIN_ROOT}.bin
S19      := ${BIN_ROOT}.s19

########################################################################
# Compiler & Linker Configuration
########################################################################

# System root directory (defaults to EWL directory)
ifndef SYSROOT
	SYSROOT := ${VLE_EWL_DIR}
endif

# Specs file for linker (defines library search paths and system calls)
ifndef SPECS
	SPECS := ewl_c9x_noio.specs
endif

# What the selected EWL specs file does. clang has no specs files, and a build
# of the EWL from the submodule has to know the libraries either way.
# The ewl_c9x* specs include lib_c99.prefix and link libc99, the ewl_c* specs
# include lib_ewl.prefix and link libc, and the *_hosted specs add libhosted.
# A project with a specs file of its own sets EWL_PREFIX and EWL_LIBS
# (EWL_LIBS may be empty: no C library).
SPECS_C9X := ${findstring c9x,${SPECS}}
SPECS_HOSTED := ${findstring hosted,${SPECS}}
ifeq (${origin EWL_PREFIX},undefined)
	ifneq (${SPECS_C9X},)
		EWL_PREFIX := lib_c99.prefix
	else
		EWL_PREFIX := lib_ewl.prefix
	endif
endif
ifeq (${origin EWL_LIBS},undefined)
	ifneq (${SPECS_C9X},)
		EWL_LIBS := c99 m rt
	else
		EWL_LIBS := c m rt
	endif
	ifneq (${SPECS_HOSTED},)
		EWL_LIBS += hosted
	endif
endif

# The EWL libraries, in the multilib directories GCC names: lib/<cpu> for
# soft-float and lib/<cpu>/fp for hard-float. A built EWL has them; for the
# submodule they are built per toolchain in build/e200_ewl2.
ifdef EWL_FROM_SUBMODULE
	EWL_BUILD_DIR := ${abspath ${E200MK_DIR}}/build/e200_ewl2/${TOOLCHAIN}
	EWL_LIB_ROOT  := ${EWL_BUILD_DIR}/lib
else
	EWL_LIB_ROOT  := ${VLE_EWL_DIR}/lib
endif
ifndef EWL_LIB_DIR
	EWL_LIB_DIR := ${EWL_LIB_ROOT}/${CPU}${if ${filter hard-float,${MACH_OPTS}},/fp}
endif

########################################################################
# Source File Lists
########################################################################

# Initialize source file lists (only if not already defined)
# These can be extended by board configs or project Makefiles
ifndef SRC_C
	SRC_C :=
endif
ifndef SRC_S
	SRC_S :=
endif
ifndef SRC_LD
	SRC_LD :=
endif
ifndef SYMBOLS
	SYMBOLS :=
endif
ifndef OPT_FLAGS
	OPT_FLAGS :=
endif
ifndef MACH_OPTS
	MACH_OPTS :=
endif
ifndef INCLUDE
	INCLUDE :=
endif

# Gather source files from project src/ directory
# Uses find with -print0 and xargs to properly handle filenames with spaces
# Only searches immediate subdirectory (maxdepth 1) for build performance
SRC_C += ${shell find "${PROJ_DIR}/src" -maxdepth 1 -name "*.c" -type f -print0 | xargs -0 -I {} realpath {} 2>/dev/null | tr '\n' ' '}
SRC_S += ${shell find "${PROJ_DIR}/src" -maxdepth 1 -name "*.S" -type f -print0 | xargs -0 -I {} realpath {} 2>/dev/null | tr '\n' ' '}

# Calculate object file names from source files
# Objects of the project's own sources sit next to them. Sources from outside
# the project directory (the board's startup code in platform/${MCU}/Startup_Code)
# compile into the project directory instead, found through vpath: an object
# shared by all projects would be written by two of them building at once
# (make -j in examples/), and reused by a project built with the other
# TOOLCHAIN.
OUTSIDE_C := ${filter-out ${PROJ_DIR}/%,${SRC_C}}
OUTSIDE_S := ${filter-out ${PROJ_DIR}/%,${SRC_S}}
OBJ_C := ${patsubst %.c,%.o,${filter ${PROJ_DIR}/%,${SRC_C}}}
OBJ_C += ${patsubst %.c,${PROJ_DIR}/%.o,${notdir ${OUTSIDE_C}}}
OBJ_S := ${patsubst %.S,%.o,${filter ${PROJ_DIR}/%,${SRC_S}}}
OBJ_S += ${patsubst %.S,${PROJ_DIR}/%.o,${notdir ${OUTSIDE_S}}}
OBJS  := ${OBJ_C} ${OBJ_S}
vpath %.c ${sort ${dir ${OUTSIDE_C}}}
vpath %.S ${sort ${dir ${OUTSIDE_S}}}

########################################################################
# Include Directories
########################################################################

# Standard include directories
# Project headers
INCLUDE += ${PROJ_DIR}/include
# EWL (Embedded Wrapper Library) headers
INCLUDE += ${VLE_EWL_DIR}/EWL_C/include
INCLUDE += ${VLE_EWL_DIR}/EWL_C/include/pa

########################################################################
# Compiler Configuration Defaults
########################################################################

# C standard version
C_STD := c99

# Default compiler warning level (can be overridden by project)
ifndef WARNINGS
	WARNINGS := all
endif

# Default debug level (1-3, where 3 is maximum debug information)
ifndef DEBUG_LVL
	DEBUG_LVL := 3
endif

########################################################################
# Compiler Flags
########################################################################

# Initialize C_FLAGS if not already defined
# Allows projects to set initial flags before appending
ifndef C_FLAGS
	C_FLAGS :=
endif

# Build compiler flags from various configuration variables
C_FLAGS += -std=${C_STD}                                    # C standard
C_FLAGS += ${TOOLCHAIN_FLAGS}                                # GCC: binary search path (-B); clang: --target
C_FLAGS += ${foreach d,${SYMBOLS},-D${d}}                   # Preprocessor definitions
C_FLAGS += ${foreach d,${OPT_FLAGS},-f${d}}                  # Optimization/feature flags
C_FLAGS += ${MACH_FLAGS}                                     # Machine-specific options
C_FLAGS += -W${WARNINGS}                                     # Warning level
C_FLAGS += -g${DEBUG_LVL}                                    # Debug information level
ifeq (${TOOLCHAIN},gcc)
C_FLAGS += -specs=${SPECS}                                   # Specs file for system calls
C_FLAGS += --sysroot="${SYSROOT}"                            # System root directory
else
C_FLAGS += -nostdinc -include ${EWL_PREFIX}                  # What the EWL specs file adds
C_FLAGS += -D__PPC_EABI__                                    # GCC predefines it; EWL headers need it
endif
C_FLAGS += ${foreach d,${call host_paths,${INCLUDE}},-I"${d}"}                  # Include directories

########################################################################
# Linker Flags
########################################################################

# Initialize LD_FLAGS if not already defined
# Allows projects to set initial flags before appending
ifndef LD_FLAGS
	LD_FLAGS :=
endif

# Build linker flags
LD_FLAGS += ${TOOLCHAIN_FLAGS}                               # GCC: binary search path (-B); clang: --target
LD_FLAGS += ${foreach d,${SRC_LD},-T"${d}"}                 # Linker script files
LD_FLAGS += -Wl,-Map,"${BIN_ROOT}.map"                      # Generate map file
LD_FLAGS += -Xlinker                                         # Pass next option to linker
LD_FLAGS += --gc-sections                                    # Remove unused sections
LD_FLAGS += ${MACH_FLAGS}                                    # Machine-specific options
ifeq (${TOOLCHAIN},gcc)
LD_FLAGS += -fno-use-linker-plugin                            # Disable LTO plugin (avoids 32/64-bit mismatch)
LD_FLAGS += -specs=${SPECS}                                   # Specs file for system calls
LD_FLAGS += --sysroot="${SYSROOT}"                           # System root directory
ifdef EWL_FROM_SUBMODULE
LD_FLAGS += -L"${EWL_LIB_DIR}"                                # EWL libraries built from the submodule
endif
else
LD_FLAGS += -nostartfiles -nostdlib                          # startup.S provides _start; libraries below
endif

# Libraries linked after the objects. GCC takes them from the specs file;
# for clang, link the EWL C library and compiler-rt (in place of libgcc).
ifndef LD_LIBS
	LD_LIBS :=
endif
ifeq (${TOOLCHAIN},llvm)
LD_LIBS += -Wl,--start-group
LD_LIBS += ${foreach l,${EWL_LIBS},${EWL_LIB_DIR}/lib${l}.a}
LD_LIBS += ${LLVM_RTLIB}
LD_LIBS += -Wl,--end-group
endif

########################################################################
# Build Targets
########################################################################

# Default target
.DEFAULT_GOAL := all

# Phony targets (not file-based)
.PHONY: all flash elf hex bin s19 clean list ewl

# Build all output formats
all: ${ELF} ${HEX} ${BIN} ${S19}

# Flash target: programs the HEX file with the opensda client
# (https://github.com/dapperfu/opensda), which starts opensda-server itself.
# OPENSDA is the client: the one in PATH, then the one in the default
# toolchain directory (/opt/e200-toolchain, C:/e200-toolchain on Windows).
OPENSDA ?= ${or ${shell command -v opensda 2>/dev/null},${E200_TOOLCHAIN_DEFAULT}/bin/opensda${EXE}}

flash: ${HEX}
	${OPENSDA} flash --verify "${HEX}"

# Individual format targets
elf: ${ELF}
hex: ${HEX}
bin: ${BIN}
s19: ${S19}

# EWL libraries: built from the submodule when VLE_EWL_DIR is not set.
# make/ewl.mk decides what is out of date, so it runs on every build; the ELF
# is linked again only when a library changed. Several projects building at
# once take turns (flock, where there is one).
ifdef EWL_FROM_SUBMODULE
ifeq (${TOOLCHAIN},gcc)
EWL_AR := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}ar
EWL_PATH := ${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin:${VLE_TOOLCHAIN_DIR}/bin
else
EWL_AR := ${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_PREFIX}llvm-ar${EXE}
EWL_PATH :=
endif
EWL_FLOCK := ${shell command -v flock 2>/dev/null}
EWL_MACH_FLAGS := ${filter-out -mhard-float -msoft-float,${MACH_FLAGS}}

# ewl_make: build one EWL library
#   ${1} multilib directory (<cpu> or <cpu>/fp)   ${2} float option
#   ${3} library file (libc99.a)
define ewl_make
@mkdir -p "${EWL_BUILD_DIR}"
+@${if ${EWL_FLOCK},${EWL_FLOCK} "${EWL_BUILD_DIR}/lock"} ${MAKE} --no-print-directory -f "${E200MK_DIR}/make/ewl.mk" \
	EWL_SRC="${VLE_EWL_DIR}" EWL_OUT="${EWL_LIB_ROOT}/${1}" EWL_OBJ="${EWL_BUILD_DIR}/obj/${1}" \
	CC="${CC}" AR="${EWL_AR}" EWL_PATH="${EWL_PATH}" \
	EWL_FLAGS="${TOOLCHAIN_FLAGS} ${EWL_MACH_FLAGS} ${2}" ${3}
endef

.PHONY: EWL_FORCE
${EWL_LIB_ROOT}/${CPU}/fp/lib%.a: EWL_FORCE
	${call ewl_make,${CPU}/fp,-mhard-float,lib$*.a}

${EWL_LIB_ROOT}/${CPU}/lib%.a: EWL_FORCE
	${call ewl_make,${CPU},-msoft-float,lib$*.a}

EWL_BUILT_LIBS := ${foreach l,${EWL_LIBS},${EWL_LIB_DIR}/lib${l}.a}
${ELF}: ${EWL_BUILT_LIBS}
endif

# The EWL libraries this project links, without the project (nothing to do
# for a built EWL)
ewl: ${EWL_BUILT_LIBS}

# ELF linking: combine all object files with linker flags
${ELF}: ${OBJS}
	${CC_ENV} ${CC} ${LD_FLAGS} ${OBJS} ${LD_LIBS} -o "$@"

# HEX conversion: Intel HEX format for programming
${HEX}: ${ELF}
	${OBJCOPY} --strip-all --output-target ihex $< "$@"

# BIN conversion: Raw binary format
${BIN}: ${ELF}
	${OBJCOPY} --strip-all --output-target binary $< "$@"

# S19 conversion: Motorola S-record format for programming
${S19}: ${ELF}
	${OBJCOPY} --strip-all --output-target srec $< $@

# Print the project directory
list:
	@echo ${PROJ_DIR}

# Clean target: remove all build artifacts
clean:
	-${RM} ${ELF}
	-${RM} ${HEX}
	-${RM} ${BIN}
	-${RM} ${S19}
	-${RM} ${OBJS}
	-${RM} ${BIN_ROOT}.map
	-${RM} ${CC_STAMP}

########################################################################
# Compilation Rules
########################################################################

# Compiler stamp: the compiler, its flags and its identity. The rules above
# depend on the source and its headers only, so objects built by a compiler
# that was since replaced were relinked as they were (Hello_World and
# ADC_MPC5744P kept Book E code from a replaced clang). Every object depends
# on this file, which is rewritten only when its text changes.
# Reference: plans/20261223_084519_rebuild-objects-on-compiler-change.md
CC_STAMP = ${PROJ_DIR}/cc.args
CC_STAMP_TEXT = ${CC} ${C_FLAGS} ${shell "${CC}" --version 2>/dev/null | head -n 1; sha256sum "${CC}" 2>/dev/null | cut -c1-16}

.PHONY: CC_FORCE
${CC_STAMP}: CC_FORCE
	@printf '%s\n' '${subst ','\'',${CC_STAMP_TEXT}}' | cmp -s - "$@" || printf '%s\n' '${subst ','\'',${CC_STAMP_TEXT}}' > "$@"

# Compile C source files to object files
# Uses argument files (@file) to work around command line length limits
# Generates dependency files (.d) for incremental builds
%.o: %.c ${CC_STAMP}
	${file >$@.args} ${foreach O,${C_FLAGS},${file >>$@.args,${O}}}
	${CC_ENV} ${CC} -MMD -MP -MF "${@:%.o=%.d}" -MT "${@}" -o "$@" -c "$<" @$@.args

# Compile Assembly source files to object files
# Same approach as C files for consistency
%.o: %.S ${CC_STAMP}
	${file >$@.args} ${foreach O,${C_FLAGS},${file >>$@.args,${O}}}
	${CC_ENV} ${CC} -MMD -MP -MF "${@:%.o=%.d}" -MT "${@}" -o "$@" -c "$<" @$@.args

# Compile sources from outside the project (found through vpath) into the
# project directory
${PROJ_DIR}/%.o: %.c ${CC_STAMP}
	${file >$@.args} ${foreach O,${C_FLAGS},${file >>$@.args,${O}}}
	${CC_ENV} ${CC} -MMD -MP -MF "${@:%.o=%.d}" -MT "${@}" -o "$@" -c "$<" @$@.args

${PROJ_DIR}/%.o: %.S ${CC_STAMP}
	${file >$@.args} ${foreach O,${C_FLAGS},${file >>$@.args,${O}}}
	${CC_ENV} ${CC} -MMD -MP -MF "${@:%.o=%.d}" -MT "${@}" -o "$@" -c "$<" @$@.args
