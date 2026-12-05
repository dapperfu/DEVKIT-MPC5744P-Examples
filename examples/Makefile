########################################################################
# Examples
#
# Every example project for the DEVKIT-MPC5744P, grouped by category.
# Runs make in every subdirectory that has a Makefile, except rust/, which
# builds with cargo: make rust in the repository root.
#
# Targets:
#   make        - Build every project below this directory
#   make clean  - Remove the build artifacts of every project below
#   make list   - Print the directories of the projects below
#
# See make/subdirs.mk for the other targets and docs/BUILDING.md for the
# toolchain variables (TOOLCHAIN=gcc or TOOLCHAIN=llvm).
########################################################################

# Path to the repository root directory
E200MK_DIR := ..

# The C categories. rust/ has its own toolchain and its own targets.
SUBDIRS := ${filter-out rust,${sort ${patsubst %/Makefile,%,${wildcard */Makefile}}}}

# Run make in each subdirectory
include ${E200MK_DIR}/make/subdirs.mk
