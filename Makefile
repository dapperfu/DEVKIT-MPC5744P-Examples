########################################################################
# DEVKIT-MPC5744P-Examples
#
# Top-level Makefile. Builds every example project for NXP's
# DEVKIT-MPC5744P board by running make in examples/, which runs make in
# each category, which runs make in each project.
#
# Targets:
#   make              - Build every C example (same as make all)
#   make clean        - Remove the build artifacts of every C example
#   make list         - Print the directory of every C example
#   make elf          - Build the ELF files only; also hex, bin and s19
#   make rust         - Build the Rust examples in examples/rust/ with the crates
#                       in rust/ (LLVM toolchain; see rust/README.md)
#   make rust-clean   - Remove the build artifacts of the Rust examples
#
# Toolchain (command line or environment; see docs/BUILDING.md):
#   make                  - clang and ld.lld, the default, from
#                           /opt/e200-toolchain or LLVM_TOOLCHAIN_DIR
#   make TOOLCHAIN=gcc    - NXP GCC
#
# make -j8 builds several projects at once, and make -k carries on after a
# project fails. One project: make -C examples/basics/Hello_World
########################################################################

# Path to the repository root directory
E200MK_DIR := .

# The C examples. The Rust examples (examples/rust/) build with cargo from rust/, with their own targets below.
SUBDIRS := examples

# Run make in each subdirectory
include ${E200MK_DIR}/make/subdirs.mk

########################################################################
# Rust Examples
########################################################################

.PHONY: rust rust-clean

rust:
	+@${MAKE} --no-print-directory -C rust

rust-clean:
	+@${MAKE} --no-print-directory -C rust clean
