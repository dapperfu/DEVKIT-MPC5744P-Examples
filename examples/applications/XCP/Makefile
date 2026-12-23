########################################################################
# Examples: applications/XCP
#
# Two XCP servers, ECM1 (sine wave) and ECM2 (square wave), for one XCP
# client on one CAN bus. See README.md.
#
# Targets:
#   make        - Build ECM1 and ECM2, then copy each .elf and .a2l to build/
#   make gather - Copy the .elf and .a2l files to build/ without building
#   make clean  - Clean ECM1 and ECM2 and remove build/
#
# Other variables (TOOLCHAIN=gcc, XCP_A2L=...) are passed to both builds.
########################################################################

ECMS  := ECM1 ECM2
BUILD := build

.PHONY: all gather clean ${ECMS}

all: ${ECMS}
	${MAKE} gather

${ECMS}:
	${MAKE} -C $@

gather:
	mkdir -p ${BUILD}
	for e in ${ECMS}; do cp $$e/$$e.elf $$e/$$e.a2l ${BUILD}/ || exit 1; done

clean:
	for e in ${ECMS}; do ${MAKE} -C $$e clean || exit 1; done
	rm -rf ${BUILD}
