#### Start MPC5744P
CPU := e200z4

# Initialize SYMBOLS if not already defined
ifndef SYMBOLS
	SYMBOLS :=
endif
SYMBOLS += MPC574xP

# Startup Assembly
SRC_S += ${realpath ${wildcard ${E200MK_DIR}/${MCU}/Startup_Code/*.S}}

# Linker Files
SRC_LD += ${realpath ${wildcard ${E200MK_DIR}/${MCU}/Linker_Files/libs.ld}}

# Determine if we are loading from RAM
ifndef RAM
	SRC_LD += ${realpath ${wildcard ${E200MK_DIR}/${MCU}/Linker_Files/57xx_flash.ld}}
	SYMBOLS += START_FROM_FLASH
else
	SRC_LD += ${realpath ${wildcard ${E200MK_DIR}/${MCU}/Linker_Files/57xx_ram.ld}}
endif

# Initialize OPT_FLAGS if not already defined
ifndef OPT_FLAGS
	OPT_FLAGS := message-length=0
	OPT_FLAGS += signed-char
	OPT_FLAGS += function-sections
	OPT_FLAGS += data-sections
endif

# Initialize MACH_OPTS if not already defined
ifndef MACH_OPTS
	MACH_OPTS := cpu=${CPU}
	MACH_OPTS += big
	MACH_OPTS += vle
	MACH_OPTS += regnames
	MACH_OPTS += hard-float
endif
