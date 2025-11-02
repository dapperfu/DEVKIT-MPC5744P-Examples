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
# Sets CURRENT_OS and RM (remove command) appropriately
ifeq (${OS},Windows_NT)
    CURRENT_OS := WINDOWS
    RM := del /F
else
    # Use uname to detect Unix-like systems
    UNAME_S := ${shell uname -s}
    ifeq (${UNAME_S},Linux)
        CURRENT_OS := LINUX
    endif
    ifeq (${UNAME_S},Darwin)
        CURRENT_OS := MAC
    endif
    # Default to rm -f for Unix-like systems (Linux, macOS, BSD, etc.)
    RM := rm -f
endif