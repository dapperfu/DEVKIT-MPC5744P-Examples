########################################################################
# Images of the Rust MPC5744P examples
#
# The counterpart of the C examples' make targets: cargo builds each
# example of devkit-mpc5744p, and llvm-objcopy of the e200/VLE LLVM turns
# the ELF into the same Intel HEX, S-record and raw binary files, with
# --strip-all as include.mk does. The linker map comes from ld.lld.
#
# Targets:
#   make                     every example into out/ (RAM=1: out-ram/)
#   make <example>           one example, for example make hello_world
#   make flash EXAMPLE=<ex>  program out/<ex>.hex with opensda
#                            (OPENSDA=/path/to/opensda)
#   make list                the example names
#   make clean               remove out/, out-ram/ and cargo's target/
#   make test                the HAL's host-side unit tests
#
# Each example produces out/<example>.elf, .hex, .s19, .bin and .map.
#
# Variables:
#   LLVM_TOOLCHAIN_DIR  LLVM build with e200 and VLE support (holds
#                       bin/powerpc-unknown-eabi-clang and the other
#                       powerpc-unknown-eabi- tools); if unset,
#                       /opt/e200-toolchain, then the
#                       powerpc-unknown-eabi-clang in PATH
#   RAM                 if set, link for SRAM (cargo feature ram) into
#                       out-ram/, with its own cargo target directory
#   CARGO               cargo command (default: cargo)
#   XCP_A2L             the A2L generator of the xcp-tooling repository
#                       (default: xcp-a2l), for make out/<example>.a2l
########################################################################

CARGO ?= cargo
TARGET := powerpc-e200z4-none-eabivle
# The examples are in ../examples/rust/<category>/, as the C examples are in
# ../examples/<category>/. Each is an example of devkit-mpc5744p (Cargo.toml).
EXAMPLES := $(sort $(basename $(notdir $(wildcard ../examples/rust/*/*.rs))))

# The LLVM toolchain, as include.mk finds it for TOOLCHAIN=llvm. Not needed
# to clean, list or test.
ifeq ($(filter clean list test,$(MAKECMDGOALS)),)
  # The tools go by their target triplet names; a plain clang is not
  # looked for
  LLVM_TRIPLE := powerpc-unknown-eabi
  ifndef LLVM_TOOLCHAIN_DIR
    LLVM_DEFAULT := /opt/e200-toolchain
    ifneq ($(wildcard $(LLVM_DEFAULT)/bin/$(LLVM_TRIPLE)-clang),)
      LLVM_TOOLCHAIN_DIR := $(LLVM_DEFAULT)
    else
      CLANG_IN_PATH := $(shell command -v $(LLVM_TRIPLE)-clang 2>/dev/null)
      ifeq ($(CLANG_IN_PATH),)
        $(error LLVM toolchain not found in $(LLVM_DEFAULT). Set LLVM_TOOLCHAIN_DIR to an LLVM build with e200 and VLE support)
      endif
      LLVM_TOOLCHAIN_DIR := $(patsubst %/,%,$(dir $(patsubst %/,%,$(dir $(CLANG_IN_PATH)))))
    endif
  endif
  OBJCOPY := $(LLVM_TOOLCHAIN_DIR)/bin/$(LLVM_TRIPLE)-llvm-objcopy
  ifeq ($(wildcard $(OBJCOPY)),)
    $(error $(OBJCOPY) not found. Set LLVM_TOOLCHAIN_DIR to an LLVM build with e200 and VLE support)
  endif
  # The same check as include.mk: stock LLVM has no e200 or VLE.
  LLVM_CLANG := $(wildcard $(LLVM_TOOLCHAIN_DIR)/bin/$(LLVM_TRIPLE)-clang)
  ifeq ($(LLVM_CLANG),)
    $(error $(LLVM_TOOLCHAIN_DIR)/bin has no $(LLVM_TRIPLE)-clang. Set LLVM_TOOLCHAIN_DIR to an LLVM build with e200 and VLE support)
  endif
  LLVM_PROBE := $(shell $(LLVM_CLANG) --target=$(LLVM_TRIPLE) -mcpu=e200z4251n3 -mvle -fsyntax-only -x c /dev/null >/dev/null 2>&1 || echo fail)
  ifneq ($(LLVM_PROBE),)
    $(error $(LLVM_CLANG) does not accept -mcpu=e200z4251n3 -mvle. Point LLVM_TOOLCHAIN_DIR at an LLVM build with e200 and VLE support)
  endif
endif
export LLVM_TOOLCHAIN_DIR

# Flash (default) or RAM build. The RAM build has its own cargo target
# directory, so switching does not rebuild everything.
ifdef RAM
  OUT := out-ram
  FEATURES := --features ram
  TARGET_DIR := target/ram
else
  OUT := out
  FEATURES :=
  TARGET_DIR := target
endif

.PHONY: all list flash clean test FORCE $(EXAMPLES)

# One cargo at a time: concurrent runs only wait for each other's lock on
# the build directory, while each run uses every job slot.
.NOTPARALLEL:

all: $(EXAMPLES)

list:
	@printf '%s\n' $(EXAMPLES)

# make <example>: all images of one example.
$(EXAMPLES): %: $(OUT)/%.elf $(OUT)/%.hex $(OUT)/%.s19 $(OUT)/%.bin

$(OUT):
	mkdir -p $@

# cargo decides whether the example is up to date, so it always runs; the
# map file is an extra linker argument of this example only. The leading +
# hands make's job slots to cargo, which builds in parallel itself.
$(OUT)/%.elf: FORCE | $(OUT)
	+$(CARGO) rustc --release -p devkit-mpc5744p --example $* $(FEATURES) --target-dir $(TARGET_DIR) \
		-- -C link-arg=-Map=$(abspath $(OUT))/$*.map
	cp -p $(TARGET_DIR)/$(TARGET)/release/examples/$* $@

$(OUT)/%.hex: $(OUT)/%.elf
	$(OBJCOPY) --strip-all --output-target ihex $< $@

$(OUT)/%.s19: $(OUT)/%.elf
	$(OBJCOPY) --strip-all --output-target srec $< $@

$(OUT)/%.bin: $(OUT)/%.elf
	$(OBJCOPY) --strip-all --output-target binary $< $@

# A2L file for the XCP master, of an example with XCP variables
# (buttons_pot_can): make out/<example>.a2l. xcp-a2l reads the map file, the
# ELF file (DWARF types, xcp_symbols section) and an nm symbol list, as for
# the C example.
XCP_A2L ?= xcp-a2l

# Data symbols: "address size type name"
$(OUT)/%.sym: $(OUT)/%.elf
	$(LLVM_TOOLCHAIN_DIR)/bin/powerpc-unknown-eabi-llvm-nm -S --defined-only $< | awk 'NF == 4 && $$3 ~ /^[bBdDgGsS]$$/' > $@

$(OUT)/%.a2l: $(OUT)/%.elf $(OUT)/%.sym
	$(XCP_A2L) --map $(OUT)/$*.map --elf $< --sym $(OUT)/$*.sym --out $@

# Program one example on the board (the C examples' make flash).
ifneq ($(filter flash,$(MAKECMDGOALS)),)
  ifeq ($(filter $(EXAMPLE),$(EXAMPLES)),)
    $(error Name the example to flash: make flash EXAMPLE=<example> (make list shows them))
  endif
endif
# OPENSDA is the client: the one in PATH, then /opt/e200-toolchain/bin/opensda.
OPENSDA ?= $(or $(shell command -v opensda 2>/dev/null),/opt/e200-toolchain/bin/opensda)
flash: $(OUT)/$(EXAMPLE).hex
	$(OPENSDA) flash --verify $<

clean:
	rm -rf out out-ram
	$(CARGO) clean

# Host-side unit tests of the HAL's logic (the register encoders and the
# driver arithmetic). The e200 target's configuration in this directory
# (build-std, the e200 linker) cannot build for the host, and cargo reads the
# configuration of every parent directory, so the tests run in a copy of the
# sources under $(HOME)/.cache, outside this tree, with its own target
# directory (kept between runs).
HOST_TEST := $(HOME)/.cache/mpc5744p-host-test
test:
	mkdir -p $(HOST_TEST)
	tar --exclude=./target --exclude=./out --exclude=./out-ram --exclude=./.cargo -cf - . | tar -C $(HOST_TEST) -xf -
	cd $(HOST_TEST) && $(CARGO) test -p mpc5744p-hal --no-default-features
