########################################################################
# MPC5744P Board Configuration for CMake
#
# The CMake counterpart of make/MPC5744P.mk: CPU, preprocessor symbols, startup
# code, linker scripts and compiler options for the MPC5744P (e200z4251n3
# core, VLE code). Included by devkit.cmake; a project can set SYMBOLS, OPT_FLAGS
# or MACH_OPTS before including devkit.cmake to extend or replace them.
########################################################################

# CPU core type for NXP GCC, which has no -mcpu for the e200z4251n3 and builds
# for it with -mcpu=e200z4 -mvle. It also names the EWL library directory.
set(CPU "e200z4")
# CPU core type for clang, which models the core itself: VLE only, scalar
# single-precision floating point without SPE, and the core MPU instructions
set(LLVM_CPU "e200z4251n3")

########################################################################
# Preprocessor Symbols
########################################################################

# Board identification symbol
list(APPEND SYMBOLS MPC574xP)

########################################################################
# Startup Code and Linker Scripts
########################################################################

# Startup assembly code (boot sequence and interrupt vectors)
# A project sets STARTUP_FILES before including devkit.cmake to use its own
# start-up code
if(NOT DEFINED STARTUP_FILES)
    file(GLOB STARTUP_FILES "${E200MK_DIR}/platform/${MCU}/Startup_Code/*.S")
endif()

# Common linker script (library linking configuration)
list(APPEND LINKER_SCRIPTS "${E200MK_DIR}/platform/${MCU}/Linker_Files/libs.ld")

# Memory layout: flash by default, RAM if RAM is set (environment or CMake)
# A project sets FLASH_LD before including devkit.cmake to use a flash layout
# of its own
if(NOT DEFINED FLASH_LD)
    set(FLASH_LD "${E200MK_DIR}/platform/${MCU}/Linker_Files/57xx_flash.ld")
endif()
if(DEFINED ENV{RAM} OR DEFINED RAM)
    # Reading RAM here also keeps CMake from calling -DRAM=1 unused
    message(STATUS "${MCU}: linking to run from RAM (RAM=${RAM}$ENV{RAM})")
    list(APPEND LINKER_SCRIPTS "${E200MK_DIR}/platform/${MCU}/Linker_Files/57xx_ram.ld")
else()
    list(APPEND LINKER_SCRIPTS "${FLASH_LD}")
    list(APPEND SYMBOLS START_FROM_FLASH)
endif()

########################################################################
# Compiler Optimization Flags (passed as -f<flag>)
########################################################################

if(NOT DEFINED OPT_FLAGS)
    set(OPT_FLAGS
        "message-length=0"   # Suppress warning message length limits
        "signed-char"        # Treat char as signed
        "function-sections"  # Place each function in its own section (for --gc-sections)
        "data-sections"      # Place each data item in its own section (for --gc-sections)
    )
endif()

########################################################################
# Machine-Specific Compiler Options (passed as -m<option>)
########################################################################

if(NOT DEFINED MACH_OPTS)
    set(MACH_OPTS
        "cpu=${CPU}"         # Target CPU core (LLVM_CPU for clang)
        "big-endian"         # Big-endian byte order (clang has no -mbig)
        "vle"                # Variable Length Encoding mode (compact instructions)
        "regnames"           # Use register names in assembly output
        "hard-float"         # Use hardware floating-point unit
    )
endif()
