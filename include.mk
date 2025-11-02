##########
# DEVKIT-Makefile
# Makefile for NXP's DEVKIT-MPC5744P & DEVKIT-MPC5748G developmend boards
##########

# Use bash for better variable expansion in recipes
SHELL := /bin/bash

# Determine the Project's Directory
ifndef PROJ_DIR
	PROJ_DIR:=$(realpath $(dir $(realpath ${firstword ${MAKEFILE_LIST}})))
endif

# Determine the DEVKIT-Makefile directory.
ifndef E200MK_DIR
	E200MK_DIR:=$(realpath $(dir $(realpath $(lastword $(MAKEFILE_LIST)))))
endif
	
# Include board configuration
include ${E200MK_DIR}/${MCU}.mk
include ${E200MK_DIR}/common.mk

# Skip toolchain validation for clean target
SKIP_TOOLCHAIN_CHECK := $(filter clean,$(MAKECMDGOALS))
ifeq (,$(SKIP_TOOLCHAIN_CHECK))
	# Determine the toolchain and ewl directories.
	ifndef VLE_TOOLCHAIN_DIR
		TOOLCHAIN_DEFAULT1 := ${E200MK_DIR}/powerpc-eabivle-4_9
		TOOLCHAIN_DEFAULT2 := /usr/local/gcc-4.9.4-vle
		TOOLCHAIN_DEFAULT3 := /home/jed/Downloads/extract_S32DS_Power_Linux/installer/C_/MakingInstalers/Layout/Cross_Tools_zg_ia_sf/powerpc-eabivle-4_9
		TOOLCHAIN_CHECK1 := $(wildcard ${TOOLCHAIN_DEFAULT1}/bin/powerpc-eabivle-gcc)
		TOOLCHAIN_CHECK2 := $(wildcard ${TOOLCHAIN_DEFAULT2}/bin/powerpc-eabivle-gcc)
		TOOLCHAIN_CHECK3 := $(wildcard ${TOOLCHAIN_DEFAULT3}/bin/powerpc-eabivle-gcc)
		ifeq ($(TOOLCHAIN_CHECK1),)
			ifeq ($(TOOLCHAIN_CHECK2),)
				ifeq ($(TOOLCHAIN_CHECK3),)
$(error Toolchain not found. Please install at ${TOOLCHAIN_DEFAULT1} or ${TOOLCHAIN_DEFAULT2}, or set VLE_TOOLCHAIN_DIR environment variable)
				else
					VLE_TOOLCHAIN_DIR := ${TOOLCHAIN_DEFAULT3}
				endif
			else
				VLE_TOOLCHAIN_DIR := ${TOOLCHAIN_DEFAULT2}
			endif
		else
			VLE_TOOLCHAIN_DIR := ${TOOLCHAIN_DEFAULT1}
		endif
	endif

	ifndef VLE_EWL_DIR
		VLE_EWL_DIR:=${E200MK_DIR}/e200_ewl2
	endif

	# Validate toolchain directory exists before resolving path
	TOOLCHAIN_CHECK := $(wildcard ${VLE_TOOLCHAIN_DIR}/bin/powerpc-eabivle-gcc)
	ifeq ($(TOOLCHAIN_CHECK),)
$(error VLE_TOOLCHAIN_DIR not found: ${VLE_TOOLCHAIN_DIR}. Please install the toolchain or set VLE_TOOLCHAIN_DIR environment variable)
	endif

	EWL_CHECK := $(wildcard ${VLE_EWL_DIR})
	ifeq ($(EWL_CHECK),)
$(error VLE_EWL_DIR not found: ${VLE_EWL_DIR}. Please install e200_ewl2 or set VLE_EWL_DIR environment variable)
	endif

	# Now resolve paths
	VLE_TOOLCHAIN_DIR:=$(realpath ${VLE_TOOLCHAIN_DIR})
	VLE_EWL_DIR:=$(realpath ${VLE_EWL_DIR})
	
	# Get current PATH from environment as a Make variable
	# Use $(PATH) which Make reads from environment, fallback to empty if not set
	ORIGINAL_PATH := $(or $(PATH),)
	# Create full PATH with toolchain bin prepended
	TOOLCHAIN_PATH := ${VLE_TOOLCHAIN_DIR}/bin:$(ORIGINAL_PATH)
	# Export so it's available to recipes
	export PATH := $(TOOLCHAIN_PATH)
endif

# Set PATH for recipes to use cross-compiler tools
# Note: PATH is already exported above for sub-shells
# The SHELL variable should not be modified as it breaks shell functions like $(shell)


# Prefix for cross compiler
CROSS_PREFIX:=powerpc-eabivle-
# Standard compiler utils (only define if toolchain check was done)
ifneq (,$(filter clean,$(MAKECMDGOALS)))
	CC      := /bin/false
	CXX     := /bin/false
	LD      := /bin/false
	OBJCOPY := /bin/false
	OBJDUMP := /bin/false
	SIZE    := /bin/false
	NM      := /bin/false
else
	CC      := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}gcc
	CXX     := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}g++
	LD      := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}ld
	OBJCOPY := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}objcopy
	OBJDUMP := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}objdump
	SIZE    := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}size
	NM      := ${VLE_TOOLCHAIN_DIR}/bin/${CROSS_PREFIX}nm
endif

# Determine the root binary project name.
BIN_ROOT:=${notdir ${PROJ_DIR}}
ELF:=${BIN_ROOT}.elf
HEX:=${BIN_ROOT}.hex
BIN:=${BIN_ROOT}.bin
S19:=${BIN_ROOT}.s19

# Complier & Linker Setup
ifndef SYSROOT
	SYSROOT=${VLE_EWL_DIR}
endif

ifndef SPECS
	SPECS=ewl_c9x_noio.specs
endif

# Initialize source file lists (only if not already defined)
ifndef SRC_C
	SRC_C :=
endif
ifndef SRC_S
	SRC_S :=
endif
ifndef SRC_LD
	SRC_LD :=
endif
ifndef SYMBOLS
	SYMBOLS :=
endif
ifndef OPT_FLAGS
	OPT_FLAGS :=
endif
ifndef MACH_OPTS
	MACH_OPTS :=
endif
ifndef INCLUDE
	INCLUDE :=
endif

# Gather source files.
# Use shell to properly handle filenames with spaces
SRC_C += $(shell find "${PROJ_DIR}/src" -maxdepth 1 -name "*.c" -type f -print0 | xargs -0 -I {} realpath {} 2>/dev/null | tr '\n' ' ')
SRC_S += $(shell find "${PROJ_DIR}/src" -maxdepth 1 -name "*.S" -type f -print0 | xargs -0 -I {} realpath {} 2>/dev/null | tr '\n' ' ')

# Calculate
OBJ_C = $(patsubst %.c,%.o,${SRC_C})
OBJ_S = $(patsubst %.S,%.o,${SRC_S})
OBJS = ${OBJ_C} ${OBJ_S}

# Include Directories
INCLUDE += ${PROJ_DIR}/include
INCLUDE += ${VLE_EWL_DIR}/EWL_C/include
INCLUDE += ${VLE_EWL_DIR}/EWL_C/include/pa

C_STD=c99

# Default compiler warning level
ifndef WARNINGS
	WARNINGS=all
endif

# Default debug level
ifndef DEBUG_LVL
	DEBUG_LVL=3
endif

# C Flags
C_FLAGS += -std=${C_STD}
C_FLAGS += -B${VLE_TOOLCHAIN_DIR}/bin
C_FLAGS += $(foreach d, $(SYMBOLS),-D$d)
C_FLAGS += $(foreach d, $(OPT_FLAGS),-f$d)
C_FLAGS += $(foreach d, $(MACH_OPTS),-m$d)
C_FLAGS += -W${WARNINGS}
C_FLAGS += -g${DEBUG_LVL}
C_FLAGS += -specs=${SPECS}
C_FLAGS += --sysroot="${SYSROOT}"
C_FLAGS += $(foreach d, $(INCLUDE),-I"$d")

# Linker Flags
LD_FLAGS += $(foreach d, $(SRC_LD),-T"$d")
LD_FLAGS += -Wl,-Map,"${BIN_ROOT}.map"
LD_FLAGS += -Xlinker
LD_FLAGS += --gc-sections
LD_FLAGS += $(foreach d, $(MACH_OPTS),-m$d)
LD_FLAGS += -specs=${SPECS}
LD_FLAGS += --sysroot="${SYSROOT}"

.DEFAULT: all
.PHONY: all
all: ${ELF} ${HEX} ${BIN} ${S19}

.PHONY: flash
flash: ${ELF}
	osf flash ${ELF}

.PHONY: elf hex bin s19
elf: ${ELF}
hex: ${HEX}
bin: ${BIN}
s19: ${S19}

${ELF}: ${OBJS}
	PATH="${VLE_TOOLCHAIN_DIR}/bin:$$$$PATH" $(CC) $(LD_FLAGS) $(OBJS) -o "$@"

${HEX}: ${ELF}
	${OBJCOPY} --strip-all --output-target ihex $< "$@"
	
${BIN}: ${ELF}
	${OBJCOPY} --strip-all --output-target binary $< "$@"
	
${S19}: ${ELF}
	${OBJCOPY} --strip-all --output-target srec $< $@

.PHONY: clean
clean:
	-${RM} ${ELF}
	-${RM} ${HEX}
	-${RM} ${BIN}
	-${RM} ${S19}
	-${RM} ${OBJS}
	-${RM} ${BIN_ROOT}.map

%.o: %.c
	$(file >$@.args) $(foreach O,${C_FLAGS},$(file >>$@.args,$O))
	$(CC) -MMD -MP -MF"${@:%.o=%.d}" -MT"${@}" -o "$@" -c "$<" @$@.args
	
%.o: %.S
	$(file >$@.args) $(foreach O,${C_FLAGS},$(file >>$@.args,$O))
	$(CC) -MMD -MP -MF"${@:%.o=%.d}" -MT"${@}" -o "$@" -c "$<" @$@.args
