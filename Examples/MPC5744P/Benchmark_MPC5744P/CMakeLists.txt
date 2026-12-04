########################################################################
# Benchmark_MPC5744P
#
# The CMake counterpart of this directory's Makefile. See description.txt.
#
#   cmake -B build-gcc && cmake --build build-gcc
#   cmake -B build-llvm -DTOOLCHAIN=llvm && cmake --build build-llvm
#
# Options (-D when configuring), as the Makefile variables of the same name:
#   TOOLCHAIN=gcc   gcc (NXP GCC) or llvm (clang, ld.lld and compiler-rt)
#   OPT=2           optimisation level: 0, 1, 2, 3 or s
#   TARGET_MS=1000  time of the fastest implementation of each operation
#
# The ELF, HEX, BIN and S19 files are written to this directory, so build
# with one toolchain at a time or copy them away.
########################################################################

cmake_minimum_required(VERSION 3.15)

# Target microcontroller model
set(MCU "MPC5744P")

# Path to DEVKIT-Makefile root directory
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
endif()

set(SYMBOLS
    "BENCH_TARGET_MS=${TARGET_MS}UL"
    "BENCH_OPT_NAME=\\\"O${OPT}\\\""
    "BENCH_TOOLCHAIN_NAME=\\\"${TOOLCHAIN}\\\""
)

# No C library. GCC: bench.specs is the EWL specs file with libgcc only.
# clang has no specs files: EWL_PREFIX and EWL_LIBS say what bench.specs does,
# and compiler-rt takes the place of libgcc.
set(SPECS "${BENCH_DIR}/bench.specs")
set(EWL_PREFIX "lib_c99.prefix")
set(EWL_LIBS "")

# Include the main build rules
include("${E200MK_DIR}/cmake/devkit.cmake")

########################################################################
# Assembly sources and the single-precision kernels
########################################################################

target_sources(${PROJ_NAME}.elf PRIVATE
    "${BENCH_DIR}/asm/cpu.S"
    "${BENCH_DIR}/asm/boot_header.S"
)

# One source, compiled hard-float and soft-float. The later -m option wins
# over the -mhard-float of the common flags.
foreach(F32_KIND hard soft)
    string(TOUPPER "${F32_KIND}" F32_KIND_UPPER)
    add_library(kern_f32_${F32_KIND} OBJECT "${BENCH_DIR}/fp/kern_f32.c")
    target_compile_options(kern_f32_${F32_KIND} PRIVATE "-m${F32_KIND}-float")
    target_compile_definitions(kern_f32_${F32_KIND} PRIVATE "KERN_F32_${F32_KIND_UPPER}")
    target_include_directories(kern_f32_${F32_KIND} PRIVATE ${INCLUDE_DIRS})
    if(TOOLCHAIN STREQUAL "llvm" AND F32_KIND STREQUAL "soft")
        # The soft-float object links against the program's hard-float
        # compiler-rt, so clang need not look for a soft-float library set
        target_compile_options(kern_f32_${F32_KIND} PRIVATE "-Wno-missing-multilib")
    endif()
    target_sources(${PROJ_NAME}.elf PRIVATE $<TARGET_OBJECTS:kern_f32_${F32_KIND}>)
endforeach()
