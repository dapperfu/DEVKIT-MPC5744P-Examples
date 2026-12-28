########################################################################
# Common Utilities and OS Detection
#
# This file provides utility functions and operating system detection
# for cross-platform compatibility.
########################################################################

########################################################################
# Utility Functions
########################################################################

# dir_if_exists - Returns the first argument (directory) if the file or
# directory named by concatenating the first and optionally second argument
# (directory and optional filename) exists
#
# Usage: $(call dir_if_exists,path/to/dir,optional_file)
# Example: $(call dir_if_exists,${HOME}/.local,bin) returns ${HOME}/.local if .local/bin exists
dir_if_exists = ${if ${wildcard ${1}${2}},${1}}

########################################################################
# Operating System Detection
########################################################################

# Detect the host operating system for cross-platform compatibility
# Sets CURRENT_OS. On Windows, uname prints MSYS_NT-*, MINGW64_NT-* or
# CYGWIN_NT-*; the OS variable of Windows does not reach every MSYS2 make.
UNAME_S := ${shell uname -s}
ifneq "${findstring _NT,${UNAME_S}}${filter Windows_NT,${OS}}" ""
    CURRENT_OS := WINDOWS
    # The recipes are written for bash and the POSIX tools of MSYS2. Started
    # from PowerShell or cmd, PATH has the find.exe and sort.exe of Windows
    # first, which are other programs.
    ifeq "${filter /usr/bin:%,${firstword ${PATH}}}" ""
        export PATH := /usr/bin:${PATH}
    endif
    # clang assembles through a temporary file. An MSYS2 make started from
    # Git Bash gets neither TMP nor TEMP.
    ifeq "${TMP}${TEMP}" ""
        export TMP := ${shell cygpath -m /tmp}
        export TEMP := ${TMP}
    endif
else
    ifeq (${UNAME_S},Linux)
        CURRENT_OS := LINUX
    endif
    ifeq (${UNAME_S},Darwin)
        CURRENT_OS := MAC
    endif
endif

# Every recipe runs in a POSIX shell, on Windows too
RM := rm -f

########################################################################
# Host Differences
########################################################################

# E200_TOOLCHAIN_DEFAULT - where the e200 LLVM toolchain is installed
# EXE                    - suffix of the host's programs
# host_paths             - the paths in ${1} as the compiler reads them. MSYS2
#                          converts /c/dir to C:/dir on a command line, but
#                          not inside an argument file (@file).
ifeq (${CURRENT_OS},WINDOWS)
    E200_TOOLCHAIN_DEFAULT := C:/e200-toolchain
    EXE := .exe
    host_paths = ${if ${strip ${1}},${shell cygpath -m ${1}}}
else
    E200_TOOLCHAIN_DEFAULT := /opt/e200-toolchain
    EXE :=
    host_paths = ${1}
endif

# The target triplet of the LLVM toolchain: clang's --target, and the prefix
# of its tools' names (${LLVM_TRIPLE}-clang, ${LLVM_TRIPLE}-ld.lld,
# ${LLVM_TRIPLE}-llvm-objcopy)
LLVM_TRIPLE := powerpc-unknown-eabi

# llvm_prefix - what the tools' names in the LLVM toolchain ${1} start with:
# the triplet, or nothing for the Windows toolchain, which has the plain names
# (clang.exe, ld.lld.exe, llvm-objcopy.exe) only
llvm_prefix = ${if ${and ${filter WINDOWS,${CURRENT_OS}},${if ${wildcard ${1}/bin/${LLVM_TRIPLE}-clang${EXE}},,plain}},,${LLVM_TRIPLE}-}
