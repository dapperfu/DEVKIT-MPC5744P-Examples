########################################################################
# RGB_LED_Blink
#
# The three colours of the RGB LED blink, written in LLVM IR: red at 0.5 Hz,
# green at 1 Hz and blue at 2 Hz, with the timings of Hello_World_FreeRTOS.
# See description.txt.
#
# The program is src/rgb_led_blink.ll, compiled by clang. The startup code
# (platform/MPC5744P/Startup_Code/startup.S) and the linker script are the
# shared ones of every project. There is no C code in this project.
#
# Only the LLVM toolchain builds the IR. With TOOLCHAIN=gcc the project is
# skipped.
#
#   make                  - Build with clang (ELF, HEX, BIN, S19)
#   make clean            - Remove build artifacts
#   make flash            - Flash to board (requires opensda)
########################################################################

# Target microcontroller model
MCU := MPC5744P

# Path to the repository root directory
E200MK_DIR := ../../..

# The toolchain, as make/include.mk selects it: llvm unless given
TOOLCHAIN_SELECTED := ${or ${TOOLCHAIN},llvm}

ifneq (${TOOLCHAIN_SELECTED},llvm)

# The IR is built by clang only: nothing to do with the GCC toolchain
.PHONY: all elf hex bin s19 clean list flash
all elf hex bin s19 clean list flash:
	@echo "RGB_LED_Blink is written in LLVM IR and is built with TOOLCHAIN=llvm only: skipped"

else

# This directory, as include.mk works it out
PROJ_DIR := ${realpath ${dir ${realpath ${firstword ${MAKEFILE_LIST}}}}}

# The IR program, and its object file (next to the source, as for a C file)
LL_SRC := ${PROJ_DIR}/src/rgb_led_blink.ll
LL_OBJ := ${PROJ_DIR}/src/rgb_led_blink.o

# Include the main build system
include ${E200MK_DIR}/make/include.mk

# The IR object is linked with the startup code and the other objects
OBJS += ${LL_OBJ}
${ELF}: ${LL_OBJ}

# Compile the IR with clang, for the same target and machine options as C
${LL_OBJ}: ${LL_SRC}
	${CC_ENV} ${CC} ${TOOLCHAIN_FLAGS} ${MACH_FLAGS} -c "$<" -o "$@"

endif
