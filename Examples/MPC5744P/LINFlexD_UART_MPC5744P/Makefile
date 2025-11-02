########################################################################
# Project Makefile Template
#
# This is a minimal Makefile for projects using the DEVKIT-Makefile system.
# It configures the target MCU and includes the main build system.
#
# Required Variables:
#   MCU         - Target microcontroller (e.g., MPC5744P)
#   E200MK_DIR  - Path to DEVKIT-Makefile root directory (relative to this file)
#
# The included include.mk provides all build targets:
#   make        - Build all formats (ELF, HEX, BIN, S19)
#   make clean  - Remove build artifacts
#   make flash  - Flash to board (requires opensda_flasher)
########################################################################

# Target microcontroller model
MCU := MPC5744P

# Path to DEVKIT-Makefile root directory
# Adjust this path based on your project's location relative to DEVKIT-Makefile
E200MK_DIR := ../../..

# Include the main build system
include ${E200MK_DIR}/include.mk
