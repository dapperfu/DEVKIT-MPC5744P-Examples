########################################################################
# MPC5744P Board Configuration
# 
# This file configures the build system for the MPC5744P development board.
# It defines CPU architecture, compiler flags, linker scripts, and startup code.
#
# The MPC5744P uses the e200z4251n3 core (MPC5744P Reference Manual ch. 14), an
# e200z4 that runs VLE (Variable Length Encoding) code only.
########################################################################

# CPU core type for NXP GCC, which has no -mcpu for the e200z4251n3 and builds
# for it with -mcpu=e200z4 -mvle. It also names the EWL library directory.
CPU := e200z4
# CPU core type for clang, which models the core itself: VLE only, scalar
# single-precision floating point without SPE, and the core MPU instructions
LLVM_CPU := e200z4251n3

########################################################################
# Preprocessor Symbols
########################################################################

# Initialize SYMBOLS if not already defined
ifndef SYMBOLS
	SYMBOLS :=
endif
# Board identification symbol
SYMBOLS += MPC574xP

########################################################################
# Startup Code and Linker Scripts
########################################################################

# Add startup assembly code (boot sequence and interrupt vectors)
# A project sets STARTUP_S before including include.mk to use its own
# start-up code
ifndef STARTUP_S
	STARTUP_S := ${realpath ${wildcard ${E200MK_DIR}/platform/${MCU}/Startup_Code/*.S}}
endif
SRC_S += ${STARTUP_S}

# Add common linker script (library linking configuration)
SRC_LD += ${realpath ${wildcard ${E200MK_DIR}/platform/${MCU}/Linker_Files/libs.ld}}

# Determine memory layout based on RAM environment variable
# Default: Flash memory (normal operation)
# If RAM is set: RAM memory (for debugging/testing)
# A project sets FLASH_LD before including include.mk to use a flash layout of
# its own
ifndef FLASH_LD
	FLASH_LD := ${realpath ${wildcard ${E200MK_DIR}/platform/${MCU}/Linker_Files/57xx_flash.ld}}
endif
ifndef RAM
	SRC_LD += ${FLASH_LD}
	SYMBOLS += START_FROM_FLASH
else
	SRC_LD += ${realpath ${wildcard ${E200MK_DIR}/platform/${MCU}/Linker_Files/57xx_ram.ld}}
endif

########################################################################
# Compiler Optimization Flags
########################################################################

# Initialize OPT_FLAGS if not already defined
# These flags control code generation optimizations
ifndef OPT_FLAGS
	OPT_FLAGS := message-length=0     # Suppress warning message length limits
	OPT_FLAGS += signed-char          # Treat char as signed
	OPT_FLAGS += function-sections    # Place each function in its own section (for --gc-sections)
	OPT_FLAGS += data-sections        # Place each data item in its own section (for --gc-sections)
endif

########################################################################
# Machine-Specific Compiler Options
########################################################################

# Initialize MACH_OPTS if not already defined
# These options configure the compiler for the specific CPU architecture
ifndef MACH_OPTS
	MACH_OPTS := cpu=${CPU}           # Target CPU core (LLVM_CPU for clang)
	MACH_OPTS += big-endian           # Big-endian byte order (clang has no -mbig)
	MACH_OPTS += vle                  # Variable Length Encoding mode (compact instructions)
	MACH_OPTS += regnames             # Use register names in assembly output
	MACH_OPTS += hard-float          # Use hardware floating-point unit
endif
