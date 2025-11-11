##########
# DEVKIT-Makefile
# Main Makefile for NXP's DEVKIT-MPC5744P & DEVKIT-MPC5748G development boards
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
#     E200MK_DIR := ../..
#     include ${E200MK_DIR}/include.mk
#
# Environment Variables:
#   COMPILER          - Compiler to use: 'gcc' (default) or 'llvm'
#   VLE_TOOLCHAIN_DIR - Path to PowerPC EABIVLE GCC toolchain (auto-detected if not set)
#   LLVM_TOOLCHAIN_DIR - Path to LLVM toolchain (auto-detected if COMPILER=llvm)
#   VLE_EWL_DIR       - Path to Embedded Wrapper Library (defaults to ${E200MK_DIR}/e200_ewl2)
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
#   flash  - Flash ELF file to board (requires opensda_flasher)
#   clean  - Remove all build artifacts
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

# Determine the DEVKIT-Makefile root directory
# This is the directory containing include.mk, used to locate board configs
ifndef E200MK_DIR
	E200MK_DIR := ${realpath ${dir ${realpath ${lastword ${MAKEFILE_LIST}}}}}
endif

########################################################################
# Board Configuration
########################################################################

# Include board-specific configuration (e.g., MPC5744P.mk)
# Board configs define CPU, compiler flags, linker scripts, startup code
include ${E200MK_DIR}/${MCU}.mk
include ${E200MK_DIR}/common.mk

########################################################################
# Compiler Selection
########################################################################

# Default to GCC if not specified
ifndef COMPILER
	COMPILER := gcc
endif

########################################################################
# Toolchain Detection and Validation
########################################################################

# Skip toolchain validation for clean target (allows cleaning without toolchain)
SKIP_TOOLCHAIN_CHECK := ${filter clean,${MAKECMDGOALS}}
ifeq (${SKIP_TOOLCHAIN_CHECK},)
	# Determine the toolchain and ewl directories based on compiler selection
	ifeq (${COMPILER},llvm)
		# LLVM toolchain detection
		ifndef LLVM_TOOLCHAIN_DIR
			# Check if LLVM toolchain is in PATH
			CLANG_IN_PATH := ${shell which clang 2>/dev/null || which clang++ 2>/dev/null}
			ifneq (${CLANG_IN_PATH},)
				# Extract directory from full path
				LLVM_TOOLCHAIN_DIR := ${shell dirname "$$(dirname "${CLANG_IN_PATH}")" 2>/dev/null}
			else
				# Try default location
				LLVM_DEFAULT := /usr/local/s32ds-power-linux/llvm-powerpc-eabivle
				# Check for clang, clang++, or clang-22 executables (not just symlinks)
				LLVM_CHECK := ${shell if [ -f "${LLVM_DEFAULT}/bin/clang" ] && [ -x "${LLVM_DEFAULT}/bin/clang" ]; then echo "clang"; elif [ -f "${LLVM_DEFAULT}/bin/clang++" ] && [ -x "${LLVM_DEFAULT}/bin/clang++" ]; then echo "clang++"; elif [ -f "${LLVM_DEFAULT}/bin/clang-22" ] && [ -x "${LLVM_DEFAULT}/bin/clang-22" ]; then echo "clang-22"; else echo ""; fi}
				ifeq (${LLVM_CHECK},)
${error LLVM toolchain not found. Please set LLVM_TOOLCHAIN_DIR environment variable or install LLVM at ${LLVM_DEFAULT}. Note: clang/clang++ executables must exist (not just symlinks).}
				else
					LLVM_TOOLCHAIN_DIR := ${LLVM_DEFAULT}
				endif
			endif
		endif

		# Validate LLVM toolchain directory - check for actual executable files
		LLVM_CLANG_CHECK := ${shell if [ -f "${LLVM_TOOLCHAIN_DIR}/bin/clang" ] && [ -x "${LLVM_TOOLCHAIN_DIR}/bin/clang" ]; then echo "ok"; elif [ -f "${LLVM_TOOLCHAIN_DIR}/bin/clang++" ] && [ -x "${LLVM_TOOLCHAIN_DIR}/bin/clang++" ]; then echo "ok"; elif [ -f "${LLVM_TOOLCHAIN_DIR}/bin/clang-22" ] && [ -x "${LLVM_TOOLCHAIN_DIR}/bin/clang-22" ]; then echo "ok"; else echo ""; fi}
		ifeq (${LLVM_CLANG_CHECK},)
${error LLVM toolchain clang executable not found in ${LLVM_TOOLCHAIN_DIR}/bin/. Please ensure clang/clang++/clang-22 is installed and executable.}
		endif

		# Resolve LLVM toolchain path
		LLVM_TOOLCHAIN_DIR := ${realpath ${LLVM_TOOLCHAIN_DIR}}
		# Set VLE_TOOLCHAIN_DIR to LLVM for compatibility with rest of build system
		VLE_TOOLCHAIN_DIR := ${LLVM_TOOLCHAIN_DIR}
		# Also detect GCC toolchain for assembly files (LLVM doesn't support VLE assembly)
		# Try to find GCC toolchain for assembly support
		ifndef GCC_TOOLCHAIN_DIR
			GCC_TOOLCHAIN_DIR := ${shell if [ -f "/usr/local/s32ds-power-linux/powerpc-eabivle-4_9/bin/powerpc-eabivle-gcc" ]; then echo "/usr/local/s32ds-power-linux/powerpc-eabivle-4_9"; elif [ -f "/usr/local/gcc-4.9.4-vle/bin/powerpc-eabivle-gcc" ]; then echo "/usr/local/gcc-4.9.4-vle"; else GCC_IN_PATH=$$(which powerpc-eabivle-gcc 2>/dev/null); if [ -n "$$GCC_IN_PATH" ]; then dirname "$$(dirname "$$GCC_IN_PATH")"; else echo ""; fi; fi}
		endif
		ifndef GCC_TOOLCHAIN_DIR
${error GCC toolchain not found. Required for VLE assembly support when using LLVM compiler. Please install GCC toolchain.}
		endif
		GCC_TOOLCHAIN_DIR := ${realpath ${GCC_TOOLCHAIN_DIR}}
	else
		# GCC toolchain detection (original logic)
		ifndef VLE_TOOLCHAIN_DIR
		# Check if toolchain is in PATH
		GCC_IN_PATH := ${shell which powerpc-eabivle-gcc 2>/dev/null}
		ifneq (${GCC_IN_PATH},)
			# Extract directory from full path (remove /bin/powerpc-eabivle-gcc)
			VLE_TOOLCHAIN_DIR := ${shell dirname "$$(dirname "${GCC_IN_PATH}")" 2>/dev/null}
		else
			# Try default locations
			TOOLCHAIN_DEFAULT1 := /usr/local/s32ds-power-linux/powerpc-eabivle-4_9
			TOOLCHAIN_DEFAULT2 := ${E200MK_DIR}/powerpc-eabivle-4_9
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
	endif

	ifndef VLE_EWL_DIR
		EWL_DEFAULT1 := /usr/local/s32ds-power-linux/e200_ewl2
		EWL_DEFAULT2 := ${E200MK_DIR}/e200_ewl2
		EWL_CHECK1 := ${wildcard ${EWL_DEFAULT1}/lib}
		EWL_CHECK2 := ${wildcard ${EWL_DEFAULT2}/lib}
		ifeq (${EWL_CHECK1},)
			ifeq (${EWL_CHECK2},)
${error VLE_EWL_DIR not found. Please install e200_ewl2 or set VLE_EWL_DIR environment variable}
			else
				VLE_EWL_DIR := ${EWL_DEFAULT2}
			endif
		else
			VLE_EWL_DIR := ${EWL_DEFAULT1}
		endif
	endif

	# Validate toolchain directory exists before resolving path (only for GCC)
	ifeq (${COMPILER},gcc)
		TOOLCHAIN_CHECK := ${wildcard ${VLE_TOOLCHAIN_DIR}/bin/powerpc-eabivle-gcc}
		ifeq (${TOOLCHAIN_CHECK},)
${error VLE_TOOLCHAIN_DIR not found: ${VLE_TOOLCHAIN_DIR}. Please install the toolchain or set VLE_TOOLCHAIN_DIR environment variable}
		endif
	endif

	EWL_CHECK := ${wildcard ${VLE_EWL_DIR}}
	ifeq (${EWL_CHECK},)
${error VLE_EWL_DIR not found: ${VLE_EWL_DIR}. Please install e200_ewl2 or set VLE_EWL_DIR environment variable}
	endif

	# Resolve paths
	VLE_TOOLCHAIN_DIR := ${realpath ${VLE_TOOLCHAIN_DIR}}
	VLE_EWL_DIR := ${realpath ${VLE_EWL_DIR}}

	# Get current PATH from environment as a Make variable
	# Use ${PATH} which Make reads from environment, fallback to empty if not set
	ORIGINAL_PATH := ${or ${PATH},}
	# Create full PATH with toolchain bin prepended
	TOOLCHAIN_PATH := ${VLE_TOOLCHAIN_DIR}/bin:${ORIGINAL_PATH}
	# Export so it's available to recipes
	export PATH := ${TOOLCHAIN_PATH}
endif

########################################################################
# Compiler and Tool Setup
########################################################################

# Prefix for cross compiler (GCC only)
ifeq (${COMPILER},llvm)
	CROSS_PREFIX :=
else
	CROSS_PREFIX := powerpc-eabivle-
endif

# Standard compiler utils (only define if toolchain check was done)
# For clean target, use /bin/false to avoid errors when tools aren't needed
IS_CLEAN_TARGET := ${filter clean,${MAKECMDGOALS}}
ifneq (${IS_CLEAN_TARGET},)
	CC      := /bin/false
	CXX     := /bin/false
	LD      := /bin/false
	OBJCOPY := /bin/false
	OBJDUMP := /bin/false
	SIZE    := /bin/false
	NM      := /bin/false
else
	# Full paths to cross-compilation tools
	ifeq (${COMPILER},llvm)
		# LLVM toolchain tools - try to find actual executables
		CC      := ${shell if [ -f "${VLE_TOOLCHAIN_DIR}/bin/clang" ] && [ -x "${VLE_TOOLCHAIN_DIR}/bin/clang" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/clang"; elif [ -f "${VLE_TOOLCHAIN_DIR}/bin/clang++" ] && [ -x "${VLE_TOOLCHAIN_DIR}/bin/clang++" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/clang++"; elif [ -f "${VLE_TOOLCHAIN_DIR}/bin/clang-22" ] && [ -x "${VLE_TOOLCHAIN_DIR}/bin/clang-22" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/clang-22"; else echo ""; fi}
		CXX     := ${shell if [ -f "${VLE_TOOLCHAIN_DIR}/bin/clang++" ] && [ -x "${VLE_TOOLCHAIN_DIR}/bin/clang++" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/clang++"; elif [ -f "${VLE_TOOLCHAIN_DIR}/bin/clang-22" ] && [ -x "${VLE_TOOLCHAIN_DIR}/bin/clang-22" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/clang-22"; elif [ -f "${VLE_TOOLCHAIN_DIR}/bin/clang" ] && [ -x "${VLE_TOOLCHAIN_DIR}/bin/clang" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/clang"; else echo ""; fi}
		LD      := ${shell if [ -f "${VLE_TOOLCHAIN_DIR}/bin/ld.lld" ] && [ -x "${VLE_TOOLCHAIN_DIR}/bin/ld.lld" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/ld.lld"; elif [ -f "${VLE_TOOLCHAIN_DIR}/bin/lld" ] && [ -x "${VLE_TOOLCHAIN_DIR}/bin/lld" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/lld"; else echo ""; fi}
		OBJCOPY := ${VLE_TOOLCHAIN_DIR}/bin/llvm-objcopy
		OBJDUMP := ${VLE_TOOLCHAIN_DIR}/bin/llvm-objdump
		# SIZE and NM may not have LLVM equivalents, try to find them or fallback to GCC versions
		SIZE    := ${shell if [ -f "${VLE_TOOLCHAIN_DIR}/bin/llvm-size" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/llvm-size"; else which powerpc-eabivle-size 2>/dev/null || echo "${VLE_TOOLCHAIN_DIR}/../powerpc-eabivle-4_9/bin/powerpc-eabivle-size" 2>/dev/null || echo ""; fi}
		NM      := ${shell if [ -f "${VLE_TOOLCHAIN_DIR}/bin/llvm-nm" ]; then echo "${VLE_TOOLCHAIN_DIR}/bin/llvm-nm"; else which powerpc-eabivle-nm 2>/dev/null || echo "${VLE_TOOLCHAIN_DIR}/../powerpc-eabivle-4_9/bin/powerpc-eabivle-nm" 2>/dev/null || echo ""; fi}
		# Use GCC's assembler for VLE assembly (LLVM assembler doesn't support VLE syntax)
		AS      := ${shell which powerpc-eabivle-as 2>/dev/null || find /usr/local/s32ds-power-linux/powerpc-eabivle-4_9/bin -name "powerpc-eabivle-as" 2>/dev/null | head -1 || echo ""}
		# Validate that critical tools exist
		ifeq (${CC},)
${error LLVM clang compiler not found in ${VLE_TOOLCHAIN_DIR}/bin/. Please install clang/clang++/clang-22 executable.}
		endif
		ifeq (${LD},)
${error LLVM linker (ld.lld/lld) not found in ${VLE_TOOLCHAIN_DIR}/bin/. Please install lld executable.}
		endif
		ifeq (${AS},)
${error GCC assembler (powerpc-eabivle-as) not found. Required for VLE assembly support with LLVM.}
		endif
	else
		# GCC toolchain tools (original)
		CC      := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}gcc
		CXX     := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}g++
		LD      := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}ld
		OBJCOPY := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}objcopy
		OBJDUMP := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}objdump
		SIZE    := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}size
		NM      := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}nm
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
OBJ_C := ${patsubst %.c,%.o,${SRC_C}}
OBJ_S := ${patsubst %.S,%.o,${SRC_S}}
OBJS  := ${OBJ_C} ${OBJ_S}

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
ifeq (${COMPILER},llvm)
	# LLVM/Clang-specific flags
	# Clang is NOT a drop-in replacement for GCC - filter incompatible flags
	# Use -target instead of --target (Clang syntax)
	C_FLAGS += -target powerpc-none-eabivle                  # Target architecture for LLVM/Clang
	# Define __PPC_EABI__ for EWL (Embedded Wrapper Library) compatibility
	C_FLAGS += -D__PPC_EABI__                                # Required by EWL headers
	# Use GCC's assembler for inline assembly (LLVM assembler doesn't support VLE)
	# Note: -fno-integrated-as tells clang to use external assembler
	# The assembler path will be set via PATH in the recipe
	C_FLAGS += -fno-integrated-as                            # Use external assembler for VLE support
	C_FLAGS += ${foreach d,${SYMBOLS},-D${d}}               # Preprocessor definitions
	C_FLAGS += ${foreach d,${OPT_FLAGS},-f${d}}             # Optimization/feature flags
	# Filter GCC-specific MACH_OPTS for Clang
	# big = big-endian (implicit in powerpc-none-eabivle target triple)
	# vle = VLE mode (enabled by powerpc-none-eabivle target triple)
	# cpu=e200z4 = LLVM doesn't support e200z4, use e500mc as closest equivalent
	LLVM_MACH_OPTS := $(filter-out big vle cpu=e200z4 cpu=e200z2 cpu=e200z3 cpu=e200z6 cpu=e200z7,${MACH_OPTS})
	# Add e500mc CPU for LLVM (closest equivalent to e200z4 with VLE support)
	C_FLAGS += -mcpu=e500mc                                  # Use e500mc as closest LLVM-supported CPU to e200z4
	C_FLAGS += ${foreach d,${LLVM_MACH_OPTS},-m${d}}       # Machine-specific options (filtered)
	C_FLAGS += -W${WARNINGS}                                 # Warning level
	C_FLAGS += -g${DEBUG_LVL}                                # Debug information level
	# Clang doesn't support -specs flag (GCC-specific)
	# Use --sysroot for system root (Clang syntax)
	C_FLAGS += --sysroot="${SYSROOT}"                        # System root directory
	C_FLAGS += ${foreach d,${INCLUDE},-I"${d}"}             # Include directories
else
	# GCC-specific flags
	C_FLAGS += -B${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin   # Binary search path (for cc1, as, ld, etc.)
	C_FLAGS += ${foreach d,${SYMBOLS},-D${d}}               # Preprocessor definitions
	C_FLAGS += ${foreach d,${OPT_FLAGS},-f${d}}             # Optimization/feature flags
	C_FLAGS += ${foreach d,${MACH_OPTS},-m${d}}             # Machine-specific options
	C_FLAGS += -W${WARNINGS}                                 # Warning level
	C_FLAGS += -g${DEBUG_LVL}                                # Debug information level
	C_FLAGS += -specs=${SPECS}                               # Specs file for system calls
	C_FLAGS += --sysroot="${SYSROOT}"                        # System root directory
	C_FLAGS += ${foreach d,${INCLUDE},-I"${d}"}             # Include directories
endif

########################################################################
# Linker Flags
########################################################################

# Initialize LD_FLAGS if not already defined
# Allows projects to set initial flags before appending
ifndef LD_FLAGS
	LD_FLAGS :=
endif

# Build linker flags
LD_FLAGS += ${foreach d,${SRC_LD},-T"${d}"}                 # Linker script files
LD_FLAGS += -Wl,-Map,"${BIN_ROOT}.map"                      # Generate map file
ifeq (${COMPILER},llvm)
	# Use LLVM linker (lld) for Clang
	LD_FLAGS += -fuse-ld=lld                                 # Use LLVM linker
else
	LD_FLAGS += -Xlinker                                     # Pass next option to linker
endif
ifeq (${COMPILER},llvm)
	# Clang/lld: --gc-sections needs -Wl, prefix
	LD_FLAGS += -Wl,--gc-sections                               # Remove unused sections
	# Clang/lld doesn't support -fno-use-linker-plugin (GCC-specific)
	# Filter MACH_OPTS for linker (big and vle are implicit in target)
	LLVM_LD_MACH_OPTS := $(filter-out big vle,${MACH_OPTS})
	LD_FLAGS += ${foreach d,${LLVM_LD_MACH_OPTS},-m${d}}     # Machine-specific options (filtered)
	# Clang doesn't support -specs flag (GCC-specific)
	# --sysroot is handled by compiler, not needed in linker flags for Clang
else
	LD_FLAGS += --gc-sections                                    # Remove unused sections
	LD_FLAGS += -fno-use-linker-plugin                            # Disable LTO plugin (avoids 32/64-bit mismatch)
	LD_FLAGS += ${foreach d,${MACH_OPTS},-m${d}}                 # Machine-specific options
	LD_FLAGS += -specs=${SPECS}                                   # Specs file for system calls
	LD_FLAGS += --sysroot="${SYSROOT}"                           # System root directory
endif

########################################################################
# Build Targets
########################################################################

# Default target
.DEFAULT: all

# Phony targets (not file-based)
.PHONY: all flash elf hex bin s19 clean

# Build all output formats
all: ${ELF} ${HEX} ${BIN} ${S19}

# Flash target (requires opensda_flasher tool)
flash: ${ELF}
	osf flash ${ELF}

# Individual format targets
elf: ${ELF}
hex: ${HEX}
bin: ${BIN}
s19: ${S19}

# ELF linking: combine all object files with linker flags
${ELF}: ${OBJS}
ifeq (${COMPILER},llvm)
	# Use GCC linker (since we use GCC for compilation due to VLE inline assembly)
	# Build GCC-compatible linker flags (filter LLVM-specific, add GCC-specific)
	@rm -f $@.ldargs
	@for flag in ${LD_FLAGS}; do \
		case "$$flag" in \
			-fuse-ld=lld) ;; \
			--gc-sections) echo "-Wl,--gc-sections" >> $@.ldargs ;; \
			*) echo "$$flag" >> $@.ldargs ;; \
		esac; \
	done
	@echo "-specs=${SPECS}" >> $@.ldargs
	@echo "--sysroot=${SYSROOT}" >> $@.ldargs
	@echo "-Wl,--gc-sections" >> $@.ldargs
	@echo "-fno-use-linker-plugin" >> $@.ldargs
	PATH="${GCC_TOOLCHAIN_DIR}/powerpc-eabivle/bin:${GCC_TOOLCHAIN_DIR}/bin:$$PATH" ${GCC_TOOLCHAIN_DIR}/bin/powerpc-eabivle-gcc -B${GCC_TOOLCHAIN_DIR}/powerpc-eabivle/bin @$@.ldargs ${OBJS} -o "$@"
	@rm -f $@.ldargs
else
	PATH="${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin:${VLE_TOOLCHAIN_DIR}/bin:$$PATH" ${CC} -B${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin ${LD_FLAGS} ${OBJS} -o "$@"
endif

# HEX conversion: Intel HEX format for programming
${HEX}: ${ELF}
ifeq (${COMPILER},llvm)
	# Use GCC objcopy for formats LLVM doesn't support well
	${GCC_TOOLCHAIN_DIR}/bin/powerpc-eabivle-objcopy --strip-all --output-target ihex $< "$@"
else
	${OBJCOPY} --strip-all --output-target ihex $< "$@"
endif

# BIN conversion: Raw binary format
${BIN}: ${ELF}
ifeq (${COMPILER},llvm)
	# Use GCC objcopy for formats LLVM doesn't support well
	${GCC_TOOLCHAIN_DIR}/bin/powerpc-eabivle-objcopy --strip-all --output-target binary $< "$@"
else
	${OBJCOPY} --strip-all --output-target binary $< "$@"
endif

# S19 conversion: Motorola S-record format for programming
${S19}: ${ELF}
ifeq (${COMPILER},llvm)
	# LLVM objcopy doesn't support srec format, use GCC objcopy
	${GCC_TOOLCHAIN_DIR}/bin/powerpc-eabivle-objcopy --strip-all --output-target srec $< $@
else
	${OBJCOPY} --strip-all --output-target srec $< $@
endif

# Clean target: remove all build artifacts
clean:
	-${RM} ${ELF}
	-${RM} ${HEX}
	-${RM} ${BIN}
	-${RM} ${S19}
	-${RM} ${OBJS}
	-${RM} ${BIN_ROOT}.map

########################################################################
# Compilation Rules
########################################################################

# Compile C source files to object files
# Uses argument files (@file) to work around command line length limits
# Generates dependency files (.d) for incremental builds
# Note: LLVM/clang doesn't support VLE inline assembly, so use GCC for C files
%.o: %.c
	@rm -f $@.args
ifeq (${COMPILER},llvm)
	# LLVM doesn't support VLE inline assembly - use GCC for C files
	# Build GCC-compatible flags for C compilation
	@echo "-std=${C_STD}" >> $@.args
	@echo "-B${GCC_TOOLCHAIN_DIR}/powerpc-eabivle/bin" >> $@.args
	@${foreach d,${SYMBOLS},echo "-D${d}" >> $@.args;}
	@${foreach d,${OPT_FLAGS},echo "-f${d}" >> $@.args;}
	@${foreach d,${MACH_OPTS},echo "-m${d}" >> $@.args;}
	@echo "-W${WARNINGS}" >> $@.args
	@echo "-g${DEBUG_LVL}" >> $@.args
	@echo "-specs=${SPECS}" >> $@.args
	@echo "--sysroot=${SYSROOT}" >> $@.args
	@${foreach d,${INCLUDE},echo "-I${d}" >> $@.args;}
	PATH="${GCC_TOOLCHAIN_DIR}/powerpc-eabivle/bin:${GCC_TOOLCHAIN_DIR}/bin:$$PATH" ${GCC_TOOLCHAIN_DIR}/bin/powerpc-eabivle-gcc -MMD -MP -MF"${@:%.o=%.d}" -MT"${@}" -o "$@" -c "$<" @$@.args
else
	# Use GCC compiler flags
	@${foreach O,${C_FLAGS},echo "${O}" >> $@.args;}
	PATH="${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin:${VLE_TOOLCHAIN_DIR}/bin:$$PATH" ${CC} -MMD -MP -MF"${@:%.o=%.d}" -MT"${@}" -o "$@" -c "$<" @$@.args
endif

# Compile Assembly source files to object files
# For LLVM, use GCC's compiler driver for .S files (handles preprocessing and VLE assembly)
%.o: %.S
ifeq (${COMPILER},llvm)
	# Use GCC compiler driver for .S files (LLVM doesn't support VLE assembly)
	# Build GCC-compatible flags for assembly
	@rm -f $@.args
	@echo "-std=${C_STD}" >> $@.args
	@echo "-B${GCC_TOOLCHAIN_DIR}/powerpc-eabivle/bin" >> $@.args
	@${foreach d,${SYMBOLS},echo "-D${d}" >> $@.args;}
	@${foreach d,${MACH_OPTS},echo "-m${d}" >> $@.args;}
	@echo "-g${DEBUG_LVL}" >> $@.args
	@echo "-specs=${SPECS}" >> $@.args
	@echo "--sysroot=${SYSROOT}" >> $@.args
	@${foreach d,${INCLUDE},echo "-I${d}" >> $@.args;}
	PATH="${GCC_TOOLCHAIN_DIR}/powerpc-eabivle/bin:${GCC_TOOLCHAIN_DIR}/bin:$$PATH" ${GCC_TOOLCHAIN_DIR}/bin/powerpc-eabivle-gcc -MMD -MP -MF"${@:%.o=%.d}" -MT"${@}" -o "$@" -c "$<" @$@.args
else
	# Use GCC compiler driver for .S files (handles preprocessing and assembly)
	@rm -f $@.args
	@${foreach O,${C_FLAGS},echo "${O}" >> $@.args;}
	PATH="${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin:${VLE_TOOLCHAIN_DIR}/bin:$$PATH" ${CC} -MMD -MP -MF"${@:%.o=%.d}" -MT"${@}" -o "$@" -c "$<" @$@.args
endif
