cmake_minimum_required(VERSION 3.15)

# Get project directory (before project() to set up toolchain)
get_filename_component(PROJ_DIR "${CMAKE_SOURCE_DIR}" ABSOLUTE)
get_filename_component(PROJ_NAME "${PROJ_DIR}" NAME)

# Set DEVKIT-Makefile directory (relative to project)
set(E200MK_DIR "${PROJ_DIR}/../../..")
get_filename_component(E200MK_DIR "${E200MK_DIR}" ABSOLUTE)

# MCU Configuration
set(MCU "MPC5744P")
set(CPU "e200z4")

# Toolchain selection, as TOOLCHAIN in include.mk:
# gcc: NXP powerpc-eabivle GCC 4.9 (default)
# llvm: clang, ld.lld and compiler-rt built with e200 and VLE support
# Use a separate build directory for each toolchain.
if(DEFINED ENV{TOOLCHAIN})
    set(TOOLCHAIN "$ENV{TOOLCHAIN}")
elseif(NOT DEFINED TOOLCHAIN)
    set(TOOLCHAIN "gcc")
endif()
if(NOT TOOLCHAIN STREQUAL "gcc" AND NOT TOOLCHAIN STREQUAL "llvm")
    message(FATAL_ERROR "TOOLCHAIN must be gcc or llvm, not '${TOOLCHAIN}'")
endif()

# Toolchain Configuration (must be done before project())
if(TOOLCHAIN STREQUAL "gcc")
    if(DEFINED ENV{VLE_TOOLCHAIN_DIR})
        set(VLE_TOOLCHAIN_DIR "$ENV{VLE_TOOLCHAIN_DIR}")
    else()
        # Try to find toolchain in default locations
        set(TOOLCHAIN_DEFAULT1 "/usr/local/s32ds-power-linux/powerpc-eabivle-4_9")
        set(TOOLCHAIN_DEFAULT2 "${E200MK_DIR}/powerpc-eabivle-4_9")
        set(TOOLCHAIN_DEFAULT3 "/usr/local/gcc-4.9.4-vle")
        set(TOOLCHAIN_DEFAULT4 "/home/jed/Downloads/extract_S32DS_Power_Linux/installer/C_/MakingInstalers/Layout/Cross_Tools_zg_ia_sf/powerpc-eabivle-4_9")

        if(EXISTS "${TOOLCHAIN_DEFAULT1}/bin/powerpc-eabivle-gcc")
            set(VLE_TOOLCHAIN_DIR "${TOOLCHAIN_DEFAULT1}")
        elseif(EXISTS "${TOOLCHAIN_DEFAULT2}/bin/powerpc-eabivle-gcc")
            set(VLE_TOOLCHAIN_DIR "${TOOLCHAIN_DEFAULT2}")
        elseif(EXISTS "${TOOLCHAIN_DEFAULT3}/bin/powerpc-eabivle-gcc")
            set(VLE_TOOLCHAIN_DIR "${TOOLCHAIN_DEFAULT3}")
        elseif(EXISTS "${TOOLCHAIN_DEFAULT4}/bin/powerpc-eabivle-gcc")
            set(VLE_TOOLCHAIN_DIR "${TOOLCHAIN_DEFAULT4}")
        else()
            message(FATAL_ERROR "Toolchain not found. Please set VLE_TOOLCHAIN_DIR environment variable")
        endif()
    endif()

    # Validate toolchain
    if(NOT EXISTS "${VLE_TOOLCHAIN_DIR}/bin/powerpc-eabivle-gcc")
        message(FATAL_ERROR "VLE_TOOLCHAIN_DIR not found: ${VLE_TOOLCHAIN_DIR}")
    endif()
else()
    # LLVM_TOOLCHAIN_DIR holds bin/clang; default to the clang in PATH
    if(DEFINED ENV{LLVM_TOOLCHAIN_DIR})
        set(LLVM_TOOLCHAIN_DIR "$ENV{LLVM_TOOLCHAIN_DIR}")
    elseif(NOT DEFINED LLVM_TOOLCHAIN_DIR)
        find_program(CLANG_IN_PATH clang)
        if(NOT CLANG_IN_PATH)
            message(FATAL_ERROR "LLVM toolchain not found. Please set LLVM_TOOLCHAIN_DIR environment variable or add clang to PATH")
        endif()
        get_filename_component(LLVM_TOOLCHAIN_DIR "${CLANG_IN_PATH}" DIRECTORY)
        get_filename_component(LLVM_TOOLCHAIN_DIR "${LLVM_TOOLCHAIN_DIR}" DIRECTORY)
    endif()

    # Validate toolchain
    foreach(LLVM_TOOL clang ld.lld llvm-objcopy)
        if(NOT EXISTS "${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_TOOL}")
            message(FATAL_ERROR "LLVM_TOOLCHAIN_DIR=${LLVM_TOOLCHAIN_DIR} needs bin/clang, bin/ld.lld and bin/llvm-objcopy")
        endif()
    endforeach()
endif()

# EWL Directory
if(DEFINED ENV{VLE_EWL_DIR})
    set(VLE_EWL_DIR "$ENV{VLE_EWL_DIR}")
else()
    # Try to find EWL in default locations
    set(EWL_DEFAULT1 "/usr/local/s32ds-power-linux/e200_ewl2")
    set(EWL_DEFAULT2 "${E200MK_DIR}/e200_ewl2")
    
    if(EXISTS "${EWL_DEFAULT1}/lib")
        set(VLE_EWL_DIR "${EWL_DEFAULT1}")
    elseif(EXISTS "${EWL_DEFAULT2}/lib")
        set(VLE_EWL_DIR "${EWL_DEFAULT2}")
    else()
        message(FATAL_ERROR "VLE_EWL_DIR not found. Please install e200_ewl2 or set VLE_EWL_DIR environment variable")
    endif()
endif()

if(NOT EXISTS "${VLE_EWL_DIR}")
    message(FATAL_ERROR "VLE_EWL_DIR not found: ${VLE_EWL_DIR}")
endif()

# Cross-compiler prefix and compiler setup (MUST be before project())
if(TOOLCHAIN STREQUAL "gcc")
    set(CROSS_PREFIX "powerpc-eabivle-")
    set(CMAKE_C_COMPILER "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}gcc")
    set(CMAKE_CXX_COMPILER "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}g++")
    set(CMAKE_ASM_COMPILER "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}gcc")
else()
    set(CMAKE_C_COMPILER "${LLVM_TOOLCHAIN_DIR}/bin/clang")
    set(CMAKE_CXX_COMPILER "${LLVM_TOOLCHAIN_DIR}/bin/clang++")
    set(CMAKE_ASM_COMPILER "${LLVM_TOOLCHAIN_DIR}/bin/clang")
    # CMake passes --target=<triple> to clang for each language
    set(LLVM_TARGET "powerpc-unknown-eabi")
    set(CMAKE_C_COMPILER_TARGET "${LLVM_TARGET}")
    set(CMAKE_CXX_COMPILER_TARGET "${LLVM_TARGET}")
    set(CMAKE_ASM_COMPILER_TARGET "${LLVM_TARGET}")
    # Bare metal: CMake's compiler checks cannot link an executable
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
endif()

# Skip compiler tests for cross-compilation (cross-compiler tests will fail without proper flags)
set(CMAKE_C_COMPILER_WORKS TRUE CACHE INTERNAL "")
set(CMAKE_CXX_COMPILER_WORKS TRUE CACHE INTERNAL "")
set(CMAKE_ASM_COMPILER_WORKS TRUE CACHE INTERNAL "")

project(ADC_MPC5744P C ASM)

# Set objcopy and other tools
if(TOOLCHAIN STREQUAL "gcc")
    set(OBJCOPY "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}objcopy")
else()
    set(OBJCOPY "${LLVM_TOOLCHAIN_DIR}/bin/llvm-objcopy")
endif()

# SYSROOT and SPECS
if(DEFINED ENV{SYSROOT})
    set(SYSROOT "$ENV{SYSROOT}")
elseif(NOT DEFINED SYSROOT)
    set(SYSROOT "${VLE_EWL_DIR}")
endif()

if(DEFINED ENV{SPECS})
    set(SPECS "$ENV{SPECS}")
elseif(NOT DEFINED SPECS)
    set(SPECS "ewl_c9x_noio.specs")
endif()

# Symbols
set(SYMBOLS
    MPC574xP
    START_FROM_FLASH
)

# Machine options
set(MACH_OPTS
    "cpu=${CPU}"
    "big-endian"
    "vle"
    "regnames"
    "hard-float"
)

# Optimization flags
set(OPT_FLAGS
    "message-length=0"
    "signed-char"
    "function-sections"
    "data-sections"
)

# C Standard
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

# Include directories
list(APPEND INCLUDE_DIRS
    "${PROJ_DIR}/include"
    "${VLE_EWL_DIR}/EWL_C/include"
    "${VLE_EWL_DIR}/EWL_C/include/pa"
)

# Source files from project
file(GLOB SRC_C_FILES "${PROJ_DIR}/src/*.c")
file(GLOB SRC_S_FILES "${PROJ_DIR}/src/*.S")

# Startup code
file(GLOB STARTUP_FILES "${E200MK_DIR}/${MCU}/Startup_Code/*.S")
list(APPEND SRC_S_FILES ${STARTUP_FILES})

# Linker scripts
list(APPEND LINKER_SCRIPTS
    "${E200MK_DIR}/${MCU}/Linker_Files/libs.ld"
)

# RAM or FLASH mode
if(DEFINED ENV{RAM} OR DEFINED RAM)
    list(APPEND LINKER_SCRIPTS "${E200MK_DIR}/${MCU}/Linker_Files/57xx_ram.ld")
else()
    list(APPEND LINKER_SCRIPTS "${E200MK_DIR}/${MCU}/Linker_Files/57xx_flash.ld")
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
    if(SPECS MATCHES "c9x")
        set(EWL_PREFIX "lib_c99.prefix")
        set(EWL_LIBS c99 m rt)
    else()
        set(EWL_PREFIX "lib_ewl.prefix")
        set(EWL_LIBS c m rt)
    endif()
    if(SPECS MATCHES "hosted")
        list(APPEND EWL_LIBS hosted)
    endif()
    set(EWL_LIB_DIR "${VLE_EWL_DIR}/lib/${CPU}")
    if("hard-float" IN_LIST MACH_OPTS)
        set(EWL_LIB_DIR "${EWL_LIB_DIR}/fp")
    endif()
endif()

# Compiler flags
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

# Linker flags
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

# Create executable
add_executable(${PROJ_NAME}.elf
    ${SRC_C_FILES}
    ${SRC_S_FILES}
)

# Set output directory to project root (matching Makefile behavior)
set_target_properties(${PROJ_NAME}.elf PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJ_DIR}"
)

# Note: CMake uses full paths to compilers (set above), and the -B flag
# in compiler/linker flags points GCC to the powerpc-eabivle/bin directory
# for finding binaries. This matches the Makefile's PATH and -B flag approach.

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
add_custom_target(hex DEPENDS ${PROJ_NAME}.elf)
add_custom_target(bin DEPENDS ${PROJ_NAME}.elf)
add_custom_target(s19 DEPENDS ${PROJ_NAME}.elf)

# Explicit extraction targets from existing .elf file
# These can be used to extract formats from an already-built .elf without rebuilding
add_custom_target(extract_hex
    COMMAND ${OBJCOPY} --strip-all --output-target ihex "${PROJ_DIR}/${PROJ_NAME}.elf" "${PROJ_DIR}/${PROJ_NAME}.hex"
    DEPENDS "${PROJ_DIR}/${PROJ_NAME}.elf"
    COMMENT "Extracting HEX from ${PROJ_NAME}.elf"
)

add_custom_target(extract_bin
    COMMAND ${OBJCOPY} --strip-all --output-target binary "${PROJ_DIR}/${PROJ_NAME}.elf" "${PROJ_DIR}/${PROJ_NAME}.bin"
    DEPENDS "${PROJ_DIR}/${PROJ_NAME}.elf"
    COMMENT "Extracting BIN from ${PROJ_NAME}.elf"
)

add_custom_target(extract_s19
    COMMAND ${OBJCOPY} --strip-all --output-target srec "${PROJ_DIR}/${PROJ_NAME}.elf" "${PROJ_DIR}/${PROJ_NAME}.s19"
    DEPENDS "${PROJ_DIR}/${PROJ_NAME}.elf"
    COMMENT "Extracting S19 from ${PROJ_NAME}.elf"
)

# Combined target to extract all formats
add_custom_target(extract_all
    DEPENDS extract_hex extract_bin extract_s19
    COMMENT "Extracting all formats (HEX, BIN, S19) from ${PROJ_NAME}.elf"
)

# Note: CMake's default "all" target will build ${PROJ_NAME}.elf which automatically
# generates hex, bin, and s19 files via POST_BUILD commands

# Flash target (if osf is available)
find_program(OSF_TOOL "osf")
if(OSF_TOOL)
    add_custom_target(flash
        COMMAND ${OSF_TOOL} flash $<TARGET_FILE:${PROJ_NAME}.elf>
        DEPENDS ${PROJ_NAME}.elf
        COMMENT "Flashing to board"
    )
else()
    add_custom_target(flash
        COMMAND ${CMAKE_COMMAND} -E echo "Error: osf tool not found. Cannot flash to board."
        DEPENDS ${PROJ_NAME}.elf
    )
endif()

# Note: CMake provides "clean" target automatically
# Additional cleanup can be done with custom commands if needed
# The generated files will be cleaned when running "make clean" or "cmake --build . --target clean"
