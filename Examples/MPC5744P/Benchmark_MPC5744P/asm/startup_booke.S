/*
 * startup_booke.S - Start-up code in Book E instructions, for VLE=0 builds.
 *
 * The board's start-up code (MPC5744P/Startup_Code/startup.S) is VLE code.
 * This file does the same steps with Book E instructions: watchdog off,
 * registers initialised, RAM written once (ECC), .data and .sdata copied
 * from flash, .bss cleared, stack and small data pointers set, main called.
 *
 * The MPC5744P runs VLE code only. A Book E build needs an e200 core that
 * runs Book E code (for example the e200z446n3 or e200z760n3 models of the
 * QEMU e200 fork with the devkit-mpc5744p machine).
 */
        .section .startup, "ax"
        .globl  _start
_start:
/* Turn off the watchdog SWT_0: unlock with the two keys, then disable */
        lis     %r4, 0xFC05
        lis     %r3, 0
        ori     %r3, %r3, 0xC520
        stw     %r3, 0x10(%r4)
        lis     %r3, 0
        ori     %r3, %r3, 0xD928
        stw     %r3, 0x10(%r4)
        lis     %r3, 0xFF00
        ori     %r3, %r3, 0x010A
        stw     %r3, 0(%r4)

/* Flush and enable the branch target buffer (BUCSR) */
        li      %r3, 0x201
        mtspr   1013, %r3
        isync

/* Registers: defined values before they are stored (lock-step cores) */
        .irp    reg, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
        li      \reg, 0
        .endr
        .irp    reg, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
        li      \reg, 0
        .endr
        mtxer   %r1
        mtcrf   0xFF, %r1
        mtctr   %r1
        mtlr    %r1

/* Write the system RAM once, 128 bytes (32 registers) at a time, for its ECC */
        lis     %r5, __SRAM_SIZE@h
        ori     %r5, %r5, __SRAM_SIZE@l
        srwi    %r5, %r5, 7
        mtctr   %r5
        lis     %r5, __SRAM_BASE_ADDR@h
        ori     %r5, %r5, __SRAM_BASE_ADDR@l
sram_loop:
        stmw    %r0, 0(%r5)
        addi    %r5, %r5, 128
        bdnz    sram_loop

/* The same for the local data RAM */
        lis     %r5, __LOCAL_DMEM_SIZE@h
        ori     %r5, %r5, __LOCAL_DMEM_SIZE@l
        srwi    %r5, %r5, 7
        mtctr   %r5
        lis     %r5, __LOCAL_DMEM_BASE_ADDR@h
        ori     %r5, %r5, __LOCAL_DMEM_BASE_ADDR@l
ldmem_loop:
        stmw    %r0, 0(%r5)
        addi    %r5, %r5, 128
        bdnz    ldmem_loop

/* Copy .data from flash to RAM, byte by byte */
        lis     %r9, __DATA_SIZE@h
        ori     %r9, %r9, __DATA_SIZE@l
        cmpwi   %r9, 0
        beq     data_done
        mtctr   %r9
        lis     %r10, __DATA_ROM_ADDR@h
        ori     %r10, %r10, __DATA_ROM_ADDR@l
        addi    %r10, %r10, -1
        lis     %r5, __DATA_SRAM_ADDR@h
        ori     %r5, %r5, __DATA_SRAM_ADDR@l
        addi    %r5, %r5, -1
data_loop:
        lbzu    %r4, 1(%r10)
        stbu    %r4, 1(%r5)
        bdnz    data_loop
data_done:

/* Copy .sdata from flash to RAM */
        lis     %r9, __SDATA_SIZE@h
        ori     %r9, %r9, __SDATA_SIZE@l
        cmpwi   %r9, 0
        beq     sdata_done
        mtctr   %r9
        lis     %r10, __SDATA_ROM_ADDR@h
        ori     %r10, %r10, __SDATA_ROM_ADDR@l
        addi    %r10, %r10, -1
        lis     %r5, __SDATA_SRAM_ADDR@h
        ori     %r5, %r5, __SDATA_SRAM_ADDR@l
        addi    %r5, %r5, -1
sdata_loop:
        lbzu    %r4, 1(%r10)
        stbu    %r4, 1(%r5)
        bdnz    sdata_loop
sdata_done:

/* Enable machine check (MSR[ME]) */
        mfmsr   %r6
        ori     %r6, %r6, 0x1000
        mtmsr   %r6

/* Clear .bss */
        lis     %r9, __BSS_SIZE@h
        ori     %r9, %r9, __BSS_SIZE@l
        cmpwi   %r9, 0
        beq     bss_done
        mtctr   %r9
        lis     %r5, __BSS_START@h
        ori     %r5, %r5, __BSS_START@l
        addi    %r5, %r5, -1
        li      %r4, 0
bss_loop:
        stbu    %r4, 1(%r5)
        bdnz    bss_loop
bss_done:

/* Stack pointer and the small data area pointers, then main */
        lis     %r1, __SP_INIT@h
        ori     %r1, %r1, __SP_INIT@l
        lis     %r13, _SDA_BASE_@h
        ori     %r13, %r13, _SDA_BASE_@l
        lis     %r2, _SDA2_BASE_@h
        ori     %r2, %r2, _SDA2_BASE_@l
        li      %r0, 0
        stwu    %r0, -64(%r1)
        bl      main

/* main does not return; _fini is what GCC's exit code refers to */
        .globl  _fini
_fini:
        b       .
