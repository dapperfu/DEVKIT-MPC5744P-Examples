########################################################################
# DEVKIT-MPC5744P-Examples CMake build rules
#
# Included by each example's CMakeLists.txt AFTER project(), with MCU set
# and cmake/devkit-toolchain.cmake already included. The CMake counterpart
# of the build part of make/include.mk: board configuration, compiler and linker
# flags, source discovery, the ELF target and the HEX, BIN and S19 outputs.
#
# Inputs (environment variable, or CMake variable set before inclusion):
#   RAM       - If set, use the RAM linker script instead of flash
#   SYSROOT   - System root directory (defaults to ${VLE_EWL_DIR})
#   SPECS     - Specs file for linker (defaults to ewl_c9x_noio.specs)
#   WARNINGS  - Compiler warning level (defaults to all)
#   DEBUG_LVL - Debug level 1-3 (defaults to 3)
#
# Targets:
#   <project>.elf - ELF file; HEX, BIN and S19 files are made after each link
#   hex, bin, s19 - Build the ELF (and with it the HEX, BIN and S19 files)
#   extract_hex, extract_bin, extract_s19, extract_all
#                 - Convert an existing ELF without rebuilding it
#   flash         - Flash the ELF to the board (requires opensda_flasher)
#
# In a build of several projects (configured in the repository root,
# examples/ or a category) every target but <project>.elf has the project
# name in front: <project>-hex, <project>-flash, ... The prefix is in
# DEVKIT_TARGET_PREFIX for targets a project adds itself.
########################################################################

if(NOT DEFINED TOOLCHAIN)
    message(FATAL_ERROR "Include cmake/devkit-toolchain.cmake before project() and cmake/devkit.cmake after it")
endif()

# Project directory and name; output files are named after the project
get_filename_component(PROJ_DIR "${CMAKE_CURRENT_SOURCE_DIR}" ABSOLUTE)
set(PROJ_NAME "${PROJECT_NAME}")

# Target names are global to a CMake build. A project configured on its own
# has plain target names; as one of several it puts its name in front.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(DEVKIT_TARGET_PREFIX "")
else()
    set(DEVKIT_TARGET_PREFIX "${PROJ_NAME}-")
endif()

########################################################################
# Board Configuration
########################################################################

# Board configs define CPU, symbols, startup code, linker scripts and options
if(NOT EXISTS "${E200MK_DIR}/cmake/${MCU}.cmake")
    message(FATAL_ERROR "No CMake board configuration for MCU '${MCU}': ${E200MK_DIR}/cmake/${MCU}.cmake")
endif()
include("${E200MK_DIR}/cmake/${MCU}.cmake")

########################################################################
# Compiler & Linker Configuration
########################################################################

# System root directory (defaults to EWL directory)
if(DEFINED ENV{SYSROOT})
    set(SYSROOT "$ENV{SYSROOT}")
elseif(NOT DEFINED SYSROOT)
    set(SYSROOT "${VLE_EWL_DIR}")
endif()

# Specs file for linker (defines library search paths and system calls)
if(DEFINED ENV{SPECS})
    set(SPECS "$ENV{SPECS}")
elseif(NOT DEFINED SPECS)
    set(SPECS "ewl_c9x_noio.specs")
endif()

# C standard version
set(C_STD "c99")

# Warning level
if(DEFINED ENV{WARNINGS})
    set(WARNINGS "$ENV{WARNINGS}")
elseif(NOT DEFINED WARNINGS)
    set(WARNINGS "all")
endif()

# Debug level
if(DEFINED ENV{DEBUG_LVL})
    set(DEBUG_LVL "$ENV{DEBUG_LVL}")
elseif(NOT DEFINED DEBUG_LVL)
    set(DEBUG_LVL "3")
endif()

########################################################################
# Source Files and Include Directories
########################################################################

# Source files from the project src/ directory, then the startup code
file(GLOB SRC_C_FILES "${PROJ_DIR}/src/*.c")
file(GLOB SRC_S_FILES "${PROJ_DIR}/src/*.S")
list(APPEND SRC_S_FILES ${STARTUP_FILES})

# Project headers, then EWL (Embedded Wrapper Library) headers
list(APPEND INCLUDE_DIRS
    "${PROJ_DIR}/include"
    "${VLE_EWL_DIR}/EWL_C/include"
    "${VLE_EWL_DIR}/EWL_C/include/pa"
)

########################################################################
# LLVM Toolchain Checks and Libraries
########################################################################

# clang takes the board config's LLVM_CPU in place of CPU when it models the
# exact core (e200z4251n3 for the MPC5744P). CPU stays the GCC name, which also
# names the EWL library directory.
if(TOOLCHAIN STREQUAL "llvm" AND DEFINED LLVM_CPU)
    list(TRANSFORM MACH_OPTS REPLACE "^cpu=${CPU}$" "cpu=${LLVM_CPU}")
endif()

# Machine options as compiler flags
foreach(MACH_OPT ${MACH_OPTS})
    list(APPEND MACH_FLAGS "-m${MACH_OPT}")
endforeach()

if(TOOLCHAIN STREQUAL "llvm")
    # Check that this clang supports the CPU and machine options
    execute_process(
        COMMAND ${CMAKE_C_COMPILER} --target=${LLVM_TARGET} ${MACH_FLAGS} -fsyntax-only -x c /dev/null
        RESULT_VARIABLE LLVM_PROBE_RESULT OUTPUT_QUIET ERROR_QUIET)
    if(NOT LLVM_PROBE_RESULT EQUAL 0)
        message(FATAL_ERROR "${CMAKE_C_COMPILER} does not accept --target=${LLVM_TARGET} ${MACH_FLAGS}. Point LLVM_TOOLCHAIN_DIR at an LLVM build with e200 and VLE support")
    endif()

    # compiler-rt builtins (in place of libgcc) for this CPU, VLE and float ABI
    execute_process(
        COMMAND ${CMAKE_C_COMPILER} --target=${LLVM_TARGET} ${MACH_FLAGS} -rtlib=compiler-rt -print-libgcc-file-name
        OUTPUT_VARIABLE LLVM_RTLIB OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT EXISTS "${LLVM_RTLIB}")
        message(FATAL_ERROR "compiler-rt builtins not found for --target=${LLVM_TARGET} ${MACH_FLAGS} (clang reports '${LLVM_RTLIB}'). Build compiler-rt for this target")
    endif()

    # clang has no specs files: apply what the selected EWL specs file does.
    # The ewl_c9x* specs include lib_c99.prefix and link libc99, the ewl_c*
    # specs include lib_ewl.prefix and link libc, and the *_hosted specs add
    # libhosted. The libraries come from the same multilib directory GCC picks.
    # A project with a specs file of its own sets EWL_PREFIX and EWL_LIBS
    # (EWL_LIBS may be empty: no C library).
    if(SPECS MATCHES "c9x")
        set(EWL_PREFIX_DEFAULT "lib_c99.prefix")
        set(EWL_LIBS_DEFAULT c99 m rt)
    else()
        set(EWL_PREFIX_DEFAULT "lib_ewl.prefix")
        set(EWL_LIBS_DEFAULT c m rt)
    endif()
    if(SPECS MATCHES "hosted")
        list(APPEND EWL_LIBS_DEFAULT hosted)
    endif()
    if(NOT DEFINED EWL_PREFIX)
        set(EWL_PREFIX "${EWL_PREFIX_DEFAULT}")
    endif()
    if(NOT DEFINED EWL_LIBS)
        set(EWL_LIBS ${EWL_LIBS_DEFAULT})
    endif()
    set(EWL_LIB_DIR "${VLE_EWL_DIR}/lib/${CPU}")
    if("hard-float" IN_LIST MACH_OPTS)
        set(EWL_LIB_DIR "${EWL_LIB_DIR}/fp")
    endif()
endif()

########################################################################
# Compiler Flags
########################################################################

# Note: -specs is only for linking, not compiling
list(APPEND C_FLAGS "-std=${C_STD}")
if(TOOLCHAIN STREQUAL "gcc")
    list(APPEND C_FLAGS "-B${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin")
endif()
list(APPEND C_FLAGS
    "-W${WARNINGS}"
    "-g${DEBUG_LVL}"
)
if(TOOLCHAIN STREQUAL "gcc")
    list(APPEND C_FLAGS "--sysroot=${SYSROOT}")
else()
    # What the EWL specs file adds; GCC predefines __PPC_EABI__ and the EWL
    # headers need it
    list(APPEND C_FLAGS "-nostdinc" "-include ${EWL_PREFIX}" "-D__PPC_EABI__")
endif()

# Add symbols as -D flags
foreach(SYMBOL ${SYMBOLS})
    list(APPEND C_FLAGS "-D${SYMBOL}")
endforeach()

# Add optimization flags as -f flags
foreach(OPT_FLAG ${OPT_FLAGS})
    list(APPEND C_FLAGS "-f${OPT_FLAG}")
endforeach()

# Add machine options as -m flags
list(APPEND C_FLAGS ${MACH_FLAGS})

# Convert compiler flags list to string
string(REPLACE ";" " " C_FLAGS_STR "${C_FLAGS}")
set(CMAKE_C_FLAGS "${C_FLAGS_STR}")
set(CMAKE_ASM_FLAGS "${C_FLAGS_STR}")

########################################################################
# Linker Flags
########################################################################

if(TOOLCHAIN STREQUAL "gcc")
    list(APPEND LINKER_FLAGS "-B${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin")
endif()
list(APPEND LINKER_FLAGS
    "-Wl,-Map,${PROJ_NAME}.map"
    "-Xlinker"
    "--gc-sections"
)
if(TOOLCHAIN STREQUAL "gcc")
    list(APPEND LINKER_FLAGS
        "-fno-use-linker-plugin"
        "-specs=${SPECS}"
        "--sysroot=${SYSROOT}"
    )
else()
    # startup.S provides _start; the libraries are linked after the objects
    list(APPEND LINKER_FLAGS "-nostartfiles" "-nostdlib")
endif()

# Add machine options to linker
list(APPEND LINKER_FLAGS ${MACH_FLAGS})

# Add linker scripts
foreach(LD_SCRIPT ${LINKER_SCRIPTS})
    list(APPEND LINKER_FLAGS "-T${LD_SCRIPT}")
endforeach()

# Convert list to string for linker flags
string(REPLACE ";" " " LINKER_FLAGS_STR "${LINKER_FLAGS}")
set(CMAKE_EXE_LINKER_FLAGS "${LINKER_FLAGS_STR}")

########################################################################
# ELF Target
########################################################################

add_executable(${PROJ_NAME}.elf
    ${SRC_C_FILES}
    ${SRC_S_FILES}
)

# Set output directory to project root (matching Makefile behavior)
set_target_properties(${PROJ_NAME}.elf PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJ_DIR}"
)

# Note: CMake uses full paths to compilers (set in devkit-toolchain.cmake),
# and for GCC the -B flag in compiler/linker flags points GCC to the
# powerpc-eabivle/bin directory for finding binaries. This matches the
# Makefile's PATH and -B flag approach.

# Add include directories using CMake target command
target_include_directories(${PROJ_NAME}.elf PRIVATE ${INCLUDE_DIRS})

# Libraries after the objects. GCC takes them from the specs file; for clang,
# link the EWL C library and compiler-rt (in place of libgcc).
if(TOOLCHAIN STREQUAL "llvm")
    set(LLVM_LINK_LIBS "-Wl,--start-group")
    foreach(EWL_LIB ${EWL_LIBS})
        list(APPEND LLVM_LINK_LIBS "${EWL_LIB_DIR}/lib${EWL_LIB}.a")
    endforeach()
    list(APPEND LLVM_LINK_LIBS "${LLVM_RTLIB}" "-Wl,--end-group")
    target_link_libraries(${PROJ_NAME}.elf PRIVATE ${LLVM_LINK_LIBS})
endif()

########################################################################
# HEX, BIN and S19 Outputs
########################################################################

# Custom targets for additional output formats
add_custom_command(TARGET ${PROJ_NAME}.elf POST_BUILD
    COMMAND ${OBJCOPY} --strip-all --output-target ihex $<TARGET_FILE:${PROJ_NAME}.elf> "${PROJ_DIR}/${PROJ_NAME}.hex"
    COMMENT "Generating HEX file"
)

add_custom_command(TARGET ${PROJ_NAME}.elf POST_BUILD
    COMMAND ${OBJCOPY} --strip-all --output-target binary $<TARGET_FILE:${PROJ_NAME}.elf> "${PROJ_DIR}/${PROJ_NAME}.bin"
    COMMENT "Generating BIN file"
)

add_custom_command(TARGET ${PROJ_NAME}.elf POST_BUILD
    COMMAND ${OBJCOPY} --strip-all --output-target srec $<TARGET_FILE:${PROJ_NAME}.elf> "${PROJ_DIR}/${PROJ_NAME}.s19"
    COMMENT "Generating S19 file"
)

# Convenience targets matching Makefile behavior
# Note: hex, bin, s19 are automatically generated as POST_BUILD when building the elf
# These targets allow building them explicitly if needed
add_custom_target(${DEVKIT_TARGET_PREFIX}hex DEPENDS ${PROJ_NAME}.elf)
add_custom_target(${DEVKIT_TARGET_PREFIX}bin DEPENDS ${PROJ_NAME}.elf)
add_custom_target(${DEVKIT_TARGET_PREFIX}s19 DEPENDS ${PROJ_NAME}.elf)

# Explicit extraction targets from existing .elf file
# These can be used to extract formats from an already-built .elf without rebuilding
add_custom_target(${DEVKIT_TARGET_PREFIX}extract_hex
    COMMAND ${OBJCOPY} --strip-all --output-target ihex "${PROJ_DIR}/${PROJ_NAME}.elf" "${PROJ_DIR}/${PROJ_NAME}.hex"
    DEPENDS "${PROJ_DIR}/${PROJ_NAME}.elf"
    COMMENT "Extracting HEX from ${PROJ_NAME}.elf"
)

add_custom_target(${DEVKIT_TARGET_PREFIX}extract_bin
    COMMAND ${OBJCOPY} --strip-all --output-target binary "${PROJ_DIR}/${PROJ_NAME}.elf" "${PROJ_DIR}/${PROJ_NAME}.bin"
    DEPENDS "${PROJ_DIR}/${PROJ_NAME}.elf"
    COMMENT "Extracting BIN from ${PROJ_NAME}.elf"
)

add_custom_target(${DEVKIT_TARGET_PREFIX}extract_s19
    COMMAND ${OBJCOPY} --strip-all --output-target srec "${PROJ_DIR}/${PROJ_NAME}.elf" "${PROJ_DIR}/${PROJ_NAME}.s19"
    DEPENDS "${PROJ_DIR}/${PROJ_NAME}.elf"
    COMMENT "Extracting S19 from ${PROJ_NAME}.elf"
)

# Combined target to extract all formats
add_custom_target(${DEVKIT_TARGET_PREFIX}extract_all
    DEPENDS ${DEVKIT_TARGET_PREFIX}extract_hex ${DEVKIT_TARGET_PREFIX}extract_bin ${DEVKIT_TARGET_PREFIX}extract_s19
    COMMENT "Extracting all formats (HEX, BIN, S19) from ${PROJ_NAME}.elf"
)

# Note: CMake's default "all" target will build ${PROJ_NAME}.elf which automatically
# generates hex, bin, and s19 files via POST_BUILD commands

########################################################################
# Flash Target
########################################################################

# Flash target (if osf is available)
find_program(OSF_TOOL "osf")
if(OSF_TOOL)
    add_custom_target(${DEVKIT_TARGET_PREFIX}flash
        COMMAND ${OSF_TOOL} flash $<TARGET_FILE:${PROJ_NAME}.elf>
        DEPENDS ${PROJ_NAME}.elf
        COMMENT "Flashing to board"
    )
else()
    add_custom_target(${DEVKIT_TARGET_PREFIX}flash
        COMMAND ${CMAKE_COMMAND} -E echo "Error: osf tool not found. Cannot flash to board."
        DEPENDS ${PROJ_NAME}.elf
    )
endif()

# Note: CMake provides "clean" target automatically
# The generated files will be cleaned when running "make clean" or "cmake --build . --target clean"
