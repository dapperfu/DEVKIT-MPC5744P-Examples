########################################################################
# MPC5744P Board Configuration
# 
# This file configures the build system for the MPC5744P development board.
# It defines CPU architecture, compiler flags, linker scripts, and startup code.
#
# The MPC5744P uses the e200z4 core with Power Architecture e200z4 instruction set.
# This configuration enables VLE (Variable Length Encoding) mode for compact code.
########################################################################

# CPU core type (e200z4 for MPC5744P)
CPU := e200z4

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
SRC_S += ${realpath ${wildcard ${E200MK_DIR}/${MCU}/Startup_Code/*.S}}

# Add common linker script (library linking configuration)
SRC_LD += ${realpath ${wildcard ${E200MK_DIR}/${MCU}/Linker_Files/libs.ld}}

# Determine memory layout based on RAM environment variable
# Default: Flash memory (normal operation)
# If RAM is set: RAM memory (for debugging/testing)
ifndef RAM
	SRC_LD += ${realpath ${wildcard ${E200MK_DIR}/${MCU}/Linker_Files/57xx_flash.ld}}
	SYMBOLS += START_FROM_FLASH
else
	SRC_LD += ${realpath ${wildcard ${E200MK_DIR}/${MCU}/Linker_Files/57xx_ram.ld}}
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
	MACH_OPTS := cpu=${CPU}           # Target CPU core (e200z4)
	MACH_OPTS += big-endian           # Big-endian byte order (clang has no -mbig)
	MACH_OPTS += vle                  # Variable Length Encoding mode (compact instructions)
	MACH_OPTS += regnames             # Use register names in assembly output
	MACH_OPTS += hard-float          # Use hardware floating-point unit
endif
