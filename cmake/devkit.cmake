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
#   flash         - Flash the HEX file to the board (requires opensda; -DOPENSDA=/path/to/opensda)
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
        COMMAND ${CMAKE_C_COMPILER} --target=${LLVM_TARGET} ${MACH_FLAGS} -fsyntax-only -x c ${HOST_NULL}
        RESULT_VARIABLE LLVM_PROBE_RESULT OUTPUT_QUIET ERROR_QUIET)
    if(NOT LLVM_PROBE_RESULT EQUAL 0)
        message(FATAL_ERROR "${CMAKE_C_COMPILER} does not accept --target=${LLVM_TARGET} ${MACH_FLAGS}. Point LLVM_TOOLCHAIN_DIR at an LLVM build with e200 and VLE support")
    endif()

    # compiler-rt builtins (in place of libgcc) for this CPU, VLE and float ABI
    execute_process(
        COMMAND ${CMAKE_C_COMPILER} --target=${LLVM_TARGET} ${MACH_FLAGS} -rtlib=compiler-rt -print-libgcc-file-name
        OUTPUT_VARIABLE LLVM_RTLIB OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    file(TO_CMAKE_PATH "${LLVM_RTLIB}" LLVM_RTLIB)
    if(NOT EXISTS "${LLVM_RTLIB}")
        message(FATAL_ERROR "compiler-rt builtins not found for --target=${LLVM_TARGET} ${MACH_FLAGS} (clang reports '${LLVM_RTLIB}'). Build compiler-rt for this target")
    endif()

endif()

# What the selected EWL specs file does. clang has no specs files, and a build
# of the EWL from the submodule has to know the libraries either way.
# The ewl_c9x* specs include lib_c99.prefix and link libc99, the ewl_c* specs
# include lib_ewl.prefix and link libc, and the *_hosted specs add libhosted.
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

# The EWL libraries, in the multilib directories GCC names: lib/<cpu> for
# soft-float and lib/<cpu>/fp for hard-float. A built EWL has them; for the
# submodule they are built in the build directory.
if(EWL_FROM_SUBMODULE)
    set(EWL_BUILD_DIR "${CMAKE_BINARY_DIR}/e200_ewl2")
    set(EWL_LIB_ROOT "${EWL_BUILD_DIR}/lib")
else()
    set(EWL_LIB_ROOT "${VLE_EWL_DIR}/lib")
endif()
set(EWL_LIB_DIR "${EWL_LIB_ROOT}/${CPU}")
set(EWL_VARIANT "soft")
if("hard-float" IN_LIST MACH_OPTS)
    set(EWL_LIB_DIR "${EWL_LIB_DIR}/fp")
    set(EWL_VARIANT "fp")
endif()

# devkit_ewl_libraries(<target> <fp|soft> <library>...)
# Makes <target> wait for the EWL libraries (c99, m ...) of that float model.
# When the EWL is the submodule's, make/ewl.mk builds them: it decides what
# is out of date, so it runs on every build. One target per float model
# builds every library, whichever project asks first.
function(devkit_ewl_libraries TARGET VARIANT)
    if(NOT EWL_FROM_SUBMODULE OR NOT ARGN)
        return()
    endif()
    if(NOT TARGET e200_ewl2_${VARIANT})
        if(VARIANT STREQUAL "fp")
            set(EWL_SUBDIR "${CPU}/fp")
            set(EWL_FLOAT "-mhard-float")
        else()
            set(EWL_SUBDIR "${CPU}")
            set(EWL_FLOAT "-msoft-float")
        endif()
        set(EWL_MACH_FLAGS ${MACH_FLAGS})
        list(REMOVE_ITEM EWL_MACH_FLAGS "-mhard-float" "-msoft-float")
        if(TOOLCHAIN STREQUAL "gcc")
            set(EWL_TOOL_FLAGS "-B${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin")
            set(EWL_AR "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}ar")
            set(EWL_PATH "${VLE_TOOLCHAIN_DIR}/powerpc-eabivle/bin:${VLE_TOOLCHAIN_DIR}/bin")
        else()
            set(EWL_TOOL_FLAGS "--target=${LLVM_TARGET}")
            set(EWL_AR "${LLVM_TOOL_PREFIX}llvm-ar${HOST_EXE}")
            set(EWL_PATH "")
        endif()
        string(REPLACE ";" " " EWL_FLAGS "${EWL_TOOL_FLAGS};${EWL_MACH_FLAGS};${EWL_FLOAT}")
        # A Makefile generator passes its job server on through $(MAKE)
        if(CMAKE_GENERATOR MATCHES "Makefiles")
            set(EWL_MAKE "$(MAKE)")
        else()
            find_program(DEVKIT_MAKE NAMES gmake make REQUIRED)
            set(EWL_MAKE "${DEVKIT_MAKE}")
        endif()
        set(EWL_BYPRODUCTS "")
        foreach(EWL_LIB c99 c m rt)
            list(APPEND EWL_BYPRODUCTS "${EWL_LIB_ROOT}/${EWL_SUBDIR}/lib${EWL_LIB}.a")
        endforeach()
        add_custom_target(e200_ewl2_${VARIANT}
            COMMAND ${EWL_MAKE} --no-print-directory -f "${E200MK_DIR}/make/ewl.mk"
                    "EWL_SRC=${VLE_EWL_DIR}"
                    "EWL_OUT=${EWL_LIB_ROOT}/${EWL_SUBDIR}"
                    "EWL_OBJ=${EWL_BUILD_DIR}/obj/${EWL_SUBDIR}"
                    "CC=${CMAKE_C_COMPILER}" "AR=${EWL_AR}" "EWL_PATH=${EWL_PATH}"
                    "EWL_FLAGS=${EWL_FLAGS}" all
            BYPRODUCTS ${EWL_BYPRODUCTS}
            COMMENT "Building the EWL libraries (${EWL_SUBDIR})"
            VERBATIM)
    endif()
    add_dependencies(${TARGET} e200_ewl2_${VARIANT})
endfunction()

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
    "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/${PROJ_NAME}.map"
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

# The EWL libraries this program links, built first when they are the
# submodule's
devkit_ewl_libraries(${PROJ_NAME}.elf ${EWL_VARIANT} ${EWL_LIBS})

# Libraries after the objects. GCC takes them from the specs file (and, for
# the submodule's EWL, from the directory they were built in); for clang,
# link the EWL C library and compiler-rt (in place of libgcc).
if(TOOLCHAIN STREQUAL "gcc" AND EWL_FROM_SUBMODULE)
    target_link_directories(${PROJ_NAME}.elf PRIVATE "${EWL_LIB_DIR}")
endif()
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

# Flash target: programs the HEX file with the opensda client
# (https://github.com/dapperfu/opensda), which starts opensda-server itself.
# OPENSDA is the client: the one in PATH, then the one in the default
# toolchain directory (/opt/e200-toolchain, C:/e200-toolchain on Windows),
# or -DOPENSDA=/path/to/opensda when configuring.
find_program(OPENSDA "opensda" HINTS "${E200_TOOLCHAIN_DEFAULT}/bin")
if(OPENSDA)
    add_custom_target(${DEVKIT_TARGET_PREFIX}flash
        COMMAND ${OPENSDA} flash --verify "${PROJ_DIR}/${PROJ_NAME}.hex"
        DEPENDS ${PROJ_NAME}.elf
        COMMENT "Flashing to board"
    )
else()
    add_custom_target(${DEVKIT_TARGET_PREFIX}flash
        COMMAND ${CMAKE_COMMAND} -E echo "Error: opensda not found. Configure with -DOPENSDA=/path/to/opensda."
        COMMAND ${CMAKE_COMMAND} -E false
        DEPENDS ${PROJ_NAME}.elf
    )
endif()

# Note: CMake provides "clean" target automatically
# The generated files will be cleaned when running "make clean" or "cmake --build . --target clean"
