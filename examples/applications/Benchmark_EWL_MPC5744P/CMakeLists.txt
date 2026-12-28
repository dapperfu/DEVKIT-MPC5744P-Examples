########################################################################
# Benchmark_EWL_MPC5744P
#
# The CMake counterpart of this directory's Makefile. See description.txt.
#
#   cmake -B build-llvm && cmake --build build-llvm
#   cmake -B build-gcc -DTOOLCHAIN=gcc && cmake --build build-gcc
#
# Options (-D when configuring), as the Makefile variables of the same name:
#   TOOLCHAIN=llvm  llvm (clang, ld.lld and compiler-rt) or gcc (NXP GCC)
#   OPT=2           optimisation level: 0, 1, 2, 3 or s
#   TARGET_MS=1000  time of the fastest implementation of each operation
#
# The ELF, HEX, BIN and S19 files are written to this directory, so build
# with one toolchain at a time or copy them away.
########################################################################

cmake_minimum_required(VERSION 3.15)

# Target microcontroller model
set(MCU "MPC5744P")

# Path to the repository root directory
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

# Select the toolchain and set up its compilers (must come before project())
include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

# The project, and its output files, are named after this directory
get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)

########################################################################
# Build variant
########################################################################

set(OPT "2" CACHE STRING "Optimisation level: 0, 1, 2, 3 or s")
set(TARGET_MS "1000" CACHE STRING "Time of the fastest implementation of each operation, in ms")

set(BENCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# Optimisation, and warnings beyond -Wall as a first check of the MISRA C
# rules a compiler can see
set(C_FLAGS "-O${OPT}"
    "-Wextra" "-pedantic" "-Wconversion" "-Wsign-conversion" "-Wshadow"
    "-Wstrict-prototypes" "-Wmissing-prototypes" "-Wcast-qual")
if(TOOLCHAIN STREQUAL "llvm")
    # The EWL headers have Latin-1 comments, which clang -pedantic reports
    list(APPEND C_FLAGS "-Wno-invalid-utf8")
else()
    # What bench.specs tells the compiler: without lib_c99.prefix <math.h>
    # does not declare the float functions. cmake/devkit.cmake passes the
    # specs file to the link only; make/include.mk to the compiler as well.
    list(APPEND C_FLAGS "-nostdinc" "-include lib_c99.prefix")
endif()

set(SYMBOLS
    "BENCH_TARGET_MS=${TARGET_MS}UL"
    "BENCH_OPT_NAME=\\\"O${OPT}\\\""
    "BENCH_TOOLCHAIN_NAME=\\\"${TOOLCHAIN}\\\""
)

# The program itself links no C library: the two EWL libraries are linked
# into the kernels below. GCC: bench.specs is the EWL specs file with libgcc only.
# clang has no specs files: EWL_PREFIX and EWL_LIBS say what bench.specs does,
# and compiler-rt takes the place of libgcc.
set(SPECS "${BENCH_DIR}/bench.specs")
set(EWL_PREFIX "lib_c99.prefix")
set(EWL_LIBS "")

# Include the main build rules
include("${E200MK_DIR}/cmake/devkit.cmake")

########################################################################
# Assembly sources and the kernels
########################################################################

target_sources(${PROJ_NAME}.elf PRIVATE
    "${BENCH_DIR}/asm/cpu.S"
    "${BENCH_DIR}/asm/boot_header.S"
)

# The linker and nm of the toolchain, for the partial links below
if(TOOLCHAIN STREQUAL "gcc")
    set(BENCH_LD "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}ld")
    set(BENCH_NM "${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}nm")
else()
    set(BENCH_LD "${LLVM_TOOL_PREFIX}ld.lld${HOST_EXE}")
    set(BENCH_NM "${LLVM_TOOL_PREFIX}llvm-nm${HOST_EXE}")
endif()

# ewl/kern_ewl.c is compiled hard-float and soft-float (the later -m option
# wins over the -mhard-float of the common flags). Each object is linked
# (ld -r) with the EWL library of that float model into one relocatable
# object, in which every symbol but the kernels (kern_*) and the common
# symbols (errno) is made local. See the Makefile.
# devkit.cmake sets EWL_LIB_ROOT.
set(EWL_DIR_fp "${EWL_LIB_ROOT}/${CPU}/fp")
set(EWL_DIR_soft "${EWL_LIB_ROOT}/${CPU}")
set(EWL_FLOAT_fp "hard")
set(EWL_FLOAT_soft "soft")

foreach(IMPL fp soft)
    add_library(kern_ewl_${IMPL} OBJECT "${BENCH_DIR}/ewl/kern_ewl.c")
    target_compile_options(kern_ewl_${IMPL} PRIVATE "-fno-builtin" "-m${EWL_FLOAT_${IMPL}}-float")
    target_compile_definitions(kern_ewl_${IMPL} PRIVATE "KERN_IMPL=${IMPL}")
    target_include_directories(kern_ewl_${IMPL} PRIVATE ${INCLUDE_DIRS})
    if(TOOLCHAIN STREQUAL "llvm" AND IMPL STREQUAL "soft")
        # The soft-float object needs no soft-float compiler-rt, so clang
        # need not look for one
        target_compile_options(kern_ewl_${IMPL} PRIVATE "-Wno-missing-multilib")
    endif()

    # The EWL libraries of this float model, built first when they are the
    # submodule's
    devkit_ewl_libraries(kern_ewl_${IMPL} ${IMPL} m c99)

    set(EWL_PARTIAL "${CMAKE_CURRENT_BINARY_DIR}/ewl_${IMPL}.partial.o")
    set(EWL_OBJ "${CMAKE_CURRENT_BINARY_DIR}/ewl_${IMPL}.o")
    add_custom_command(
        OUTPUT "${EWL_OBJ}"
        COMMAND "${BENCH_LD}" -r -o "${EWL_PARTIAL}" $<TARGET_OBJECTS:kern_ewl_${IMPL}>
                --start-group "${EWL_DIR_${IMPL}}/libm.a" "${EWL_DIR_${IMPL}}/libc99.a" --end-group
        COMMAND sh -c "\"${OBJCOPY}\" --wildcard --keep-global-symbol='kern_*' $(\"${BENCH_NM}\" \"${EWL_PARTIAL}\" | awk '$2 == \"C\" { print \"--keep-global-symbol=\" $3 }') \"${EWL_PARTIAL}\" \"${EWL_OBJ}\""
        DEPENDS kern_ewl_${IMPL} $<TARGET_OBJECTS:kern_ewl_${IMPL}>
                "${EWL_DIR_${IMPL}}/libm.a" "${EWL_DIR_${IMPL}}/libc99.a"
        BYPRODUCTS "${EWL_PARTIAL}"
        COMMENT "Linking the kernels with the EWL ${IMPL} library"
        VERBATIM
    )
    set_source_files_properties("${EWL_OBJ}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    target_sources(${PROJ_NAME}.elf PRIVATE "${EWL_OBJ}")
endforeach()
