########################################################################
# Examples: llvm-ir
#
# Programs written in LLVM IR (.ll files), not in C. Runs make in every
# subdirectory that has a Makefile. The IR is built by clang, so these
# projects need TOOLCHAIN=llvm (the default).
#
# Targets:
#   make        - Build every project below this directory
#   make clean  - Remove the build artifacts of every project below
#   make list   - Print the directories of the projects below
#
# See make/subdirs.mk for the other targets and docs/BUILDING.md for the
# toolchain variables.
########################################################################

# Path to the repository root directory
E200MK_DIR := ../..

# Run make in each subdirectory
include ${E200MK_DIR}/make/subdirs.mk
