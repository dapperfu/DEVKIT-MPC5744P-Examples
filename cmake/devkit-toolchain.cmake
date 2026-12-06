########################################################################
# DEVKIT-MPC5744P-Examples CMake toolchain setup
#
# Included by every CMakeLists.txt BEFORE project(). Selects the
# toolchain and points CMake at its compilers, as the toolchain part of
# make/include.mk does for make.
#
# Inputs (environment variable, or CMake variable set before inclusion):
#   TOOLCHAIN          - llvm (clang, ld.lld and compiler-rt with e200 and VLE
#                        support, the default) or gcc (NXP powerpc-eabivle GCC)
#   VLE_TOOLCHAIN_DIR  - Path to the PowerPC EABIVLE GCC toolchain (auto-detected)
#   LLVM_TOOLCHAIN_DIR - Path to the LLVM toolchain, the directory holding
#                        bin/powerpc-unknown-eabi-clang and the other
#                        powerpc-unknown-eabi- tools (defaults to
#                        /opt/e200-toolchain, then the
#                        powerpc-unknown-eabi-clang in PATH)
#   VLE_EWL_DIR        - Path to a built Embedded Wrapper Library. When not
#                        set, the EWL is built from the e200_ewl2 submodule
#                        (third_party/e200_ewl2) in the build directory
#
# Use a separate build directory for each toolchain: CMake caches the
# compiler on the first configure.
########################################################################

# The repository root, one level above this file
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

########################################################################
# Toolchain Selection
########################################################################

if(DEFINED ENV{TOOLCHAIN})
    set(TOOLCHAIN "$ENV{TOOLCHAIN}")
elseif(NOT DEFINED TOOLCHAIN)
    set(TOOLCHAIN "llvm")
endif()
if(NOT TOOLCHAIN STREQUAL "gcc" AND NOT TOOLCHAIN STREQUAL "llvm")
    message(FATAL_ERROR "TOOLCHAIN must be gcc or llvm, not '${TOOLCHAIN}'")
endif()

########################################################################
# Toolchain Detection and Validation
########################################################################

if(TOOLCHAIN STREQUAL "gcc")
    if(DEFINED ENV{VLE_TOOLCHAIN_DIR})
        set(VLE_TOOLCHAIN_DIR "$ENV{VLE_TOOLCHAIN_DIR}")
    elseif(NOT DEFINED VLE_TOOLCHAIN_DIR)
        # Check if toolchain is in PATH, then try default locations
        find_program(GCC_IN_PATH powerpc-eabivle-gcc)
        set(TOOLCHAIN_DEFAULT1 "/usr/local/s32ds-power-linux/powerpc-eabivle-4_9")
        set(TOOLCHAIN_DEFAULT2 "${E200MK_DIR}/third_party/powerpc-eabivle-4_9")
        set(TOOLCHAIN_DEFAULT3 "/usr/local/gcc-4.9.4-vle")

        if(GCC_IN_PATH)
            # Extract directory from full path (remove /bin/powerpc-eabivle-gcc)
            get_filename_component(VLE_TOOLCHAIN_DIR "${GCC_IN_PATH}" DIRECTORY)
            get_filename_component(VLE_TOOLCHAIN_DIR "${VLE_TOOLCHAIN_DIR}" DIRECTORY)
        elseif(EXISTS "${TOOLCHAIN_DEFAULT1}/bin/powerpc-eabivle-gcc")
            set(VLE_TOOLCHAIN_DIR "${TOOLCHAIN_DEFAULT1}")
        elseif(EXISTS "${TOOLCHAIN_DEFAULT2}/bin/powerpc-eabivle-gcc")
            set(VLE_TOOLCHAIN_DIR "${TOOLCHAIN_DEFAULT2}")
        elseif(EXISTS "${TOOLCHAIN_DEFAULT3}/bin/powerpc-eabivle-gcc")
            set(VLE_TOOLCHAIN_DIR "${TOOLCHAIN_DEFAULT3}")
        else()
            message(FATAL_ERROR "Toolchain not found. Please set VLE_TOOLCHAIN_DIR environment variable or add powerpc-eabivle-gcc to PATH")
        endif()
    endif()

    if(NOT EXISTS "${VLE_TOOLCHAIN_DIR}/bin/powerpc-eabivle-gcc")
        message(FATAL_ERROR "VLE_TOOLCHAIN_DIR not found: ${VLE_TOOLCHAIN_DIR}. Please install the toolchain or set VLE_TOOLCHAIN_DIR environment variable")
    endif()
    get_filename_component(VLE_TOOLCHAIN_DIR "${VLE_TOOLCHAIN_DIR}" REALPATH)
else()
    # The tools go by their target triplet names (${LLVM_TARGET}-clang,
    # ${LLVM_TARGET}-ld.lld, ${LLVM_TARGET}-llvm-objcopy). A plain clang is
    # not looked for: it is usually the host's compiler
    set(LLVM_TARGET "powerpc-unknown-eabi")
    set(LLVM_CLANG "${LLVM_TARGET}-clang")

    if(DEFINED ENV{LLVM_TOOLCHAIN_DIR})
        set(LLVM_TOOLCHAIN_DIR "$ENV{LLVM_TOOLCHAIN_DIR}")
    elseif(NOT DEFINED LLVM_TOOLCHAIN_DIR)
        # The default location, then the ${LLVM_CLANG} in PATH
        set(LLVM_DEFAULT "/opt/e200-toolchain")
        if(EXISTS "${LLVM_DEFAULT}/bin/${LLVM_CLANG}")
            set(LLVM_TOOLCHAIN_DIR "${LLVM_DEFAULT}")
        else()
            find_program(CLANG_IN_PATH "${LLVM_CLANG}")
            if(NOT CLANG_IN_PATH)
                message(FATAL_ERROR "LLVM toolchain not found in ${LLVM_DEFAULT}. Please set LLVM_TOOLCHAIN_DIR environment variable or add ${LLVM_CLANG} to PATH")
            endif()
            # Extract directory from full path (remove /bin/${LLVM_CLANG})
            get_filename_component(LLVM_TOOLCHAIN_DIR "${CLANG_IN_PATH}" DIRECTORY)
            get_filename_component(LLVM_TOOLCHAIN_DIR "${LLVM_TOOLCHAIN_DIR}" DIRECTORY)
        endif()
    endif()

    foreach(LLVM_TOOL clang ld.lld llvm-objcopy)
        if(NOT EXISTS "${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_TARGET}-${LLVM_TOOL}")
            message(FATAL_ERROR "LLVM_TOOLCHAIN_DIR=${LLVM_TOOLCHAIN_DIR} needs bin/${LLVM_TARGET}-clang, bin/${LLVM_TARGET}-ld.lld and bin/${LLVM_TARGET}-llvm-objcopy. Please set LLVM_TOOLCHAIN_DIR environment variable")
        endif()
    endforeach()
    get_filename_component(LLVM_TOOLCHAIN_DIR "${LLVM_TOOLCHAIN_DIR}" REALPATH)
    # Full path of an LLVM tool: ${LLVM_TOOL_PREFIX}<tool>
    set(LLVM_TOOL_PREFIX "${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_TARGET}-")
endif()

# Embedded Wrapper Library (EWL), used by both toolchains: the built one
# VLE_EWL_DIR names, or else the sources in the e200_ewl2 submodule, whose
# libraries make/ewl.mk builds (see devkit.cmake). Nowhere else is searched.
if(DEFINED ENV{VLE_EWL_DIR})
    set(VLE_EWL_DIR "$ENV{VLE_EWL_DIR}")
endif()
if(NOT DEFINED EWL_FROM_SUBMODULE)
    if(DEFINED VLE_EWL_DIR)
        set(EWL_FROM_SUBMODULE FALSE)
    else()
        set(EWL_FROM_SUBMODULE TRUE)
    endif()
endif()
if(EWL_FROM_SUBMODULE)
    set(VLE_EWL_DIR "${E200MK_DIR}/third_party/e200_ewl2")
    if(NOT EXISTS "${VLE_EWL_DIR}/EWL_C/include")
        message(FATAL_ERROR "The e200_ewl2 submodule is not checked out. Run 'git submodule update --init third_party/e200_ewl2' in ${E200MK_DIR}, or set VLE_EWL_DIR to a built EWL")
    endif()
endif()

if(NOT EXISTS "${VLE_EWL_DIR}")
    message(FATAL_ERROR "VLE_EWL_DIR not found: ${VLE_EWL_DIR}")
endif()
get_filename_component(VLE_EWL_DIR "${VLE_EWL_DIR}" REALPATH)

########################################################################
# Compiler Setup
########################################################################

if(TOOLCHAIN STREQUAL "gcc")
    set(CROSS_PREFIX "powerpc-eabivle-")
    set(CMAKE_C_COMPILER "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}gcc")
    set(CMAKE_CXX_COMPILER "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}g++")
    set(CMAKE_ASM_COMPILER "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}gcc")
    set(OBJCOPY "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}objcopy")
else()
    set(CMAKE_C_COMPILER "${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_CLANG}")
    set(CMAKE_CXX_COMPILER "${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_CLANG}++")
    set(CMAKE_ASM_COMPILER "${LLVM_TOOLCHAIN_DIR}/bin/${LLVM_CLANG}")
    set(OBJCOPY "${LLVM_TOOL_PREFIX}llvm-objcopy")
    # CMake passes --target=<triple> to clang for each language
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
