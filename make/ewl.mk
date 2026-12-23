########################################################################
# EWL Library Build
#
# Builds the EWL C library, math library and runtime library from the
# sources in the e200_ewl2 submodule (third_party/e200_ewl2), with the
# compiler and the machine options of the project that needs them.
# make/include.mk runs this makefile when VLE_EWL_DIR is not set; it is not
# included by a project.
#
# The submodule's own makefiles (EWL_C/EWL_C.GCC.mak and
# EWL_Runtime/EWL_Runtime.GCC.mak) build every e200 variant with GCC only and
# write into the source tree. This makefile takes their source lists and
# flags for one variant and writes outside the submodule.
#
# Usage:
#   make -f make/ewl.mk EWL_SRC=... EWL_OUT=... EWL_OBJ=... CC=... AR=... \
#        EWL_FLAGS="..." [EWL_PATH=...] libc99.a libm.a librt.a
#
# Variables:
#   EWL_SRC    - The e200_ewl2 sources (holds EWL_C and EWL_Runtime)
#   EWL_OUT    - Directory for the libraries
#   EWL_OBJ    - Directory for the object files
#   CC, AR     - Compiler and archiver
#   EWL_PATH   - Directories put in front of PATH for the compiler (GCC finds
#                cc1 and as through it)
#   EWL_FLAGS  - Target and machine options (--target, -mcpu, -mvle, ...)
#
# Targets:
#   libc99.a   - C99 library (ewl_c9x*.specs)
#   libc.a     - C library with the reduced printf and scanf (ewl_c*.specs)
#   libm.a     - Math library
#   librt.a    - Runtime library
########################################################################

ifeq (${EWL_SRC},)
${error EWL_SRC is not set. make/ewl.mk is run by make/include.mk}
endif

CC_ENV := ${if ${EWL_PATH},PATH="${EWL_PATH}:$$PATH"}

EWL_C  := ${EWL_SRC}/EWL_C
EWL_RT := ${EWL_SRC}/EWL_Runtime

########################################################################
# Flags
########################################################################

# What config.PA-GCC.mak gives every e200 variant. clang has no -meabi.
EWL_COMMON := ${EWL_FLAGS}
EWL_COMMON += -D__PPC_EABI__=1
EWL_COMMON += ${if ${filter -mvle,${EWL_FLAGS}},-D__PPC_VLE__=1}
# No e200 core has floating-point registers, for which GCC defines _SOFT_FLOAT
# and clang does not. The EWL reads it to leave out the code that needs them.
EWL_COMMON += -D_SOFT_FLOAT=1
EWL_COMMON += -funsigned-char
EWL_COMMON += -Os -g -ffunction-sections -fdata-sections
# The library defines memset, memcpy and the like itself: without -fno-builtin
# clang turns their byte loops back into calls to them (__fill_mem -> memset ->
# __fill_mem forever for any n%4 != 0).
EWL_COMMON += -fno-builtin
EWL_COMMON += -fdebug-prefix-map="${EWL_SRC}"=e200_ewl2
# Third-party sources: their warnings are not this build's to report, and
# clang has no soft-float compiler-rt to look for (-Wmissing-multilib)
EWL_COMMON += -w
EWL_COMMON += -nostdinc
EWL_COMMON += -isystem "${EWL_C}/include"
EWL_COMMON += -isystem "${EWL_C}/src"
EWL_COMMON += -isystem "${EWL_C}/include/sun_math"
EWL_COMMON += -isystem "${EWL_RT}/include"

# Per library
EWL_FLAGS_c99 := -std=c99 -include lib_c99.prefix -D_EWL_C_LOCALE_ONLY=1
EWL_FLAGS_c   := -include lib_ewl.prefix
EWL_FLAGS_m   := -std=c99 -include libm.prefix -D_EWL_BUILDING_LIBM=1
EWL_FLAGS_rt  := -std=c99 -include lib_runtime.prefix -D_EWL_C_LOCALE_ONLY=1 -fno-builtin

########################################################################
# Sources
########################################################################

# In libc99 and in libc. small_string.c and vec_memcpy.c are in no library;
# fenv.ppc.c is in libm.
EWL_SRC_COMMON := ${wildcard ${addprefix ${EWL_C}/src/,${addsuffix /*.c,assert ctype errno locale signal stdio stdlib strings}}}
EWL_SRC_COMMON += ${EWL_C}/src/extras/str_extra.c
EWL_SRC_COMMON += ${filter-out %/small_string.c %/vec_memcpy.c %/fenv.ppc.c,${wildcard ${EWL_C}/src/pa/*.c}}
EWL_SRC_COMMON += ${wildcard ${EWL_C}/src/pa/*.S}

# The full printf and scanf are in libc99 only; libc has ewl_printf in
# their place
EWL_SRC_FORMAT := ${filter %/__printformat.c %/__scanformat.c,${EWL_SRC_COMMON}}

EWL_SRC_c99 := ${EWL_SRC_COMMON} ${wildcard ${EWL_C}/src/wchar/*.c ${EWL_C}/src/wctype/*.c}
EWL_SRC_c   := ${filter-out ${EWL_SRC_FORMAT},${EWL_SRC_COMMON}} ${wildcard ${EWL_C}/src/ewl_printf/*.c}
EWL_SRC_m   := ${wildcard ${EWL_C}/src/math/*.c} ${EWL_C}/src/pa/fenv.ppc.c
EWL_SRC_rt  := ${filter-out %/StaticInitializers.c,${wildcard ${EWL_RT}/src/*.c}}

EWL_LIBS_ALL := c99 c m rt

########################################################################
# Rules
########################################################################

.PHONY: all FORCE
all: ${foreach l,${EWL_LIBS_ALL},lib${l}.a}

# The compiler, its flags, the submodule commit and the compiler identity.
# The command line alone does not say which clang produced the objects, so a
# new compiler with the same flags used to leave the previous objects in
# place. The version line carries that compiler's revision, and the hash is
# of the compiler file itself.
EWL_STAMP := ${EWL_OBJ}/flags
EWL_CC_ID := ${shell "${CC}" --version 2>/dev/null | head -n 1; sha256sum "${CC}" 2>/dev/null | cut -c1-16}
EWL_STAMP_TEXT := ${CC} ${EWL_COMMON} ${shell git -C "${EWL_SRC}" rev-parse HEAD 2>/dev/null} ${EWL_CC_ID}

${EWL_STAMP}: FORCE
	@mkdir -p "${@D}"
	@printf '%s\n' '${subst ','\'',${EWL_STAMP_TEXT}}' | cmp -s - "$@" || printf '%s\n' '${subst ','\'',${EWL_STAMP_TEXT}}' > "$@"

# ewl_object: the rule of one object file
#   ${1} library (c99, c, m or rt)   ${2} source file
# Each file is written under another name and then renamed, so that two
# builds running at once never leave a half-written file.
define ewl_object
${EWL_OBJ}/${1}/${basename ${notdir ${2}}}.o: ${2} ${EWL_STAMP}
	@mkdir -p "$${@D}"
	@echo "CC $${@F} (EWL lib${1}.a)"
	@${CC_ENV} ${CC} ${EWL_COMMON} ${if ${filter %.c,${2}},${EWL_FLAGS_${1}}} -c "$$<" -o "$$@.$$$$$$$$" && mv -f "$$@.$$$$$$$$" "$$@"
endef

# ewl_library: the rules of one library
#   ${1} library (c99, c, m or rt)
define ewl_library
EWL_OBJS_${1} := $${foreach s,$${EWL_SRC_${1}},${EWL_OBJ}/${1}/$${basename $${notdir $${s}}}.o}
$${foreach s,$${EWL_SRC_${1}},$${eval $${call ewl_object,${1},$${s}}}}

.PHONY: lib${1}.a
lib${1}.a: ${EWL_OUT}/lib${1}.a

${EWL_OUT}/lib${1}.a: $${EWL_OBJS_${1}}
	@mkdir -p "$${@D}"
	@echo "AR $$@"
	@rm -f "$$@.$$$$$$$$" && ${AR} rcs "$$@.$$$$$$$$" $$^ && mv -f "$$@.$$$$$$$$" "$$@"
endef

${foreach l,${EWL_LIBS_ALL},${eval ${call ewl_library,${l}}}}

# The submodule has no sources for libhosted (semihosting)
.PHONY: libhosted.a
libhosted.a:
	@echo "make/ewl.mk: the e200_ewl2 sources have no libhosted. Set VLE_EWL_DIR to an EWL that has it" >&2; exit 1
