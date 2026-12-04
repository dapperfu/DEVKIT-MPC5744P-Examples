########################################################################
# Benchmark_MPC5744P
#
# The CMake counterpart of this directory's Makefile. See description.txt.
#
#   cmake -B build-vle && cmake --build build-vle
#   cmake -B build-booke -DVLE=0 && cmake --build build-booke
#
# Options (-D when configuring), as the Makefile variables of the same name:
#   VLE=1|0         VLE (default) or Book E code
#   SPE=0|1         add the SPE vector kernels
#   OPT=2           optimisation level: 0, 1, 2, 3 or s
#   TARGET_MS=1000  time of the fastest implementation of each operation
#
# Only VLE=1 SPE=0 runs on the MPC5744P. GCC only.
# The ELF, HEX, BIN and S19 files are written to this directory, so build
# one variant at a time or copy them away.
########################################################################

cmake_minimum_required(VERSION 3.15)

# Target microcontroller model
set(MCU "MPC5744P")

# Path to DEVKIT-Makefile root directory
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

# Select the toolchain and set up its compilers (must come before project())
include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")

if(NOT TOOLCHAIN STREQUAL "gcc")
    message(FATAL_ERROR "Benchmark_MPC5744P builds with TOOLCHAIN=gcc only")
endif()

# The project, and its output files, are named after this directory
get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)

########################################################################
# Build variant
########################################################################

set(VLE "1" CACHE STRING "1: VLE code, 0: Book E code")
set(SPE "0" CACHE STRING "1: add the SPE vector kernels")
set(OPT "2" CACHE STRING "Optimisation level: 0, 1, 2, 3 or s")
set(TARGET_MS "1000" CACHE STRING "Time of the fastest implementation of each operation, in ms")

set(BENCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# Machine options: those of cmake/MPC5744P.cmake, with VLE or Book E encoding
set(MACH_OPTS "cpu=e200z4" "big-endian" "regnames" "hard-float")
if(VLE)
    list(APPEND MACH_OPTS "vle")
else()
    list(APPEND MACH_OPTS "no-vle")
    # Book E start-up code in place of the board's VLE start-up code
    set(STARTUP_FILES "${BENCH_DIR}/asm/startup_booke.S")
endif()

# Optimisation, and warnings beyond -Wall as a first check of the MISRA C
# rules a compiler can see
set(C_FLAGS "-O${OPT}"
    "-Wextra" "-pedantic" "-Wconversion" "-Wsign-conversion" "-Wshadow"
    "-Wstrict-prototypes" "-Wmissing-prototypes" "-Wcast-qual")

set(SYMBOLS
    "BENCH_VLE=${VLE}"
    "BENCH_SPE=${SPE}"
    "BENCH_TARGET_MS=${TARGET_MS}UL"
    "BENCH_OPT_NAME=\\\"O${OPT}\\\""
)

# No C library: bench.specs is the EWL specs file with libgcc only
set(SPECS "${BENCH_DIR}/bench.specs")

# Include the main build rules
include("${E200MK_DIR}/cmake/devkit.cmake")

########################################################################
# Assembly sources and the single-precision kernels
########################################################################

target_sources(${PROJ_NAME}.elf PRIVATE
    "${BENCH_DIR}/asm/cpu.S"
    "${BENCH_DIR}/asm/boot_header.S"
)
if(SPE)
    target_sources(${PROJ_NAME}.elf PRIVATE "${BENCH_DIR}/asm/kern_spe.S")
endif()

# One source, compiled hard-float and soft-float. The later -m option wins
# over the -mhard-float of the common flags.
foreach(F32_KIND hard soft)
    string(TOUPPER "${F32_KIND}" F32_KIND_UPPER)
    add_library(kern_f32_${F32_KIND} OBJECT "${BENCH_DIR}/fp/kern_f32.c")
    target_compile_options(kern_f32_${F32_KIND} PRIVATE "-m${F32_KIND}-float")
    target_compile_definitions(kern_f32_${F32_KIND} PRIVATE "KERN_F32_${F32_KIND_UPPER}")
    target_include_directories(kern_f32_${F32_KIND} PRIVATE ${INCLUDE_DIRS})
    target_sources(${PROJ_NAME}.elf PRIVATE $<TARGET_OBJECTS:kern_f32_${F32_KIND}>)
endforeach()
