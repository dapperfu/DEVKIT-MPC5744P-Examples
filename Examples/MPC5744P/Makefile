########################################################################
# MPC5744P Examples Directory Makefile
#
# This Makefile provides targets to build or clean all MPC5744P example
# projects in subdirectories. It automatically discovers all subdirectories
# containing a Makefile and delegates to them.
#
# Targets:
#   make        - Build all MPC5744P example projects
#   make clean  - Clean all MPC5744P example projects
########################################################################

# Get all subdirectories that contain a Makefile
SUBMAKE := ${wildcard */Makefile}

# Create clean targets by appending .clean suffix to each Makefile path
SUBCLEAN := ${addsuffix .clean,${SUBMAKE}}

# Register phony targets
.PHONY: force clean ${SUBCLEAN}

# Build all example projects
all: ${SUBMAKE}

# Clean all example projects
clean: ${SUBCLEAN}

# Build a single project (called for each subdirectory)
${SUBMAKE}: force
	-@${MAKE} -C ${@D}

# Clean a single project (called for each subdirectory)
${SUBCLEAN}: %.clean : force
	-@${MAKE} -C ${@D} clean