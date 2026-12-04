/*
 * cpu.S - cpu_enable_spe(): set MSR[SPE] (0x02000000).
 *
 * The e200 cores with SPE raise an "SPE/embedded floating-point unavailable"
 * exception on an efs... or ev... instruction while the bit is clear. On the
 * e200z4251n3 of the MPC5744P the bit has no effect (MPC5744P Reference
 * Manual, MSR description) and the efs... instructions always work.
 */
#include "asm_macros.h"

        .text
        .globl  cpu_enable_spe
        .type   cpu_enable_spe, @function
cpu_enable_spe:
        mfmsr   %r3
        OR_HIGH(%r3, 0x0200)
        mtmsr   %r3
        ISYNC
        RETURN
        .size   cpu_enable_spe, . - cpu_enable_spe
