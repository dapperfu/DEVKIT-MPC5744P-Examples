########################################################################
# Recursive Directory Makefile
#
# Included by the Makefile of every directory that holds other directories
# (the repository root, examples/ and each category in examples/). It runs
# make in each subdirectory that has a Makefile, so a target given in any
# directory reaches every project below it.
#
# Usage, in a directory Makefile:
#   E200MK_DIR := ../..
#   include ${E200MK_DIR}/make/subdirs.mk
#
# Optional Variables (set before the include):
#   SUBDIRS - Subdirectories to run make in (default: every subdirectory
#             with a Makefile, in alphabetical order)
#
# Targets:
#   make        - Build every project below this directory (same as make all)
#   make elf    - Build the ELF files only; also hex, bin and s19
#   make clean  - Remove the build artifacts of every project below
#   make list   - Print the directories of the projects below
#
# Variables on the command line or in the environment (TOOLCHAIN,
# LLVM_TOOLCHAIN_DIR, VLE_TOOLCHAIN_DIR, VLE_EWL_DIR, RAM, ...) reach every
# project. make -j8 builds several projects at once, and make -k carries on
# after a project fails.
########################################################################

# Every subdirectory with a Makefile
ifndef SUBDIRS
	SUBDIRS := ${sort ${patsubst %/Makefile,%,${wildcard */Makefile}}}
endif

# Targets handed down to the subdirectories
SUBDIR_GOALS := all elf hex bin s19 clean list

# The targets asked for, handed down as they are (none: the default, all)
SUBDIR_ARGS := ${filter ${SUBDIR_GOALS},${MAKECMDGOALS}}

.DEFAULT_GOAL := all

.PHONY: ${SUBDIR_GOALS} ${SUBDIRS}

${SUBDIR_GOALS}: ${SUBDIRS}

# One make per subdirectory, whatever the number of targets asked for
${SUBDIRS}:
	+@${MAKE} --no-print-directory -C $@ ${SUBDIR_ARGS}
