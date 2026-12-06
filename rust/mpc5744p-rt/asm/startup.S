/* Reset entry of the MPC5744P (e200z4251n3, VLE).
 *
 * The same sequence as the board startup code of the C examples
 * (MPC5744P/Startup_Code/startup.S, GCC/clang variant, caches left off):
 *
 *   1. disable the SWT_0 watchdog (unlock keys 0xC520/0xD928, CR = 0xFF00010A)
 *   2. flush and enable the branch target buffer (BUCSR = 0x201)
 *   3. zero the GPRs and the SPRs that may be stacked, so the lockstep
 *      checker core never compares uninitialised values
 *   4. initialise the ECC of the SRAM and of the local data memory (DMEM)
 *      by writing all of it with e_stmw
 *   5. copy .data and .sdata from flash to SRAM
 *   6. set MSR[ME]
 *   7. clear .bss
 *   8. set the stack pointer (r1) and the small data bases (r13, r2)
 *   9. call main
 *
 * Symbols come from the linker script (link.x).
 */

        .section .startup, "axv"
        .globl  _start
        .type   _start, @function
_start:

/* 1. Turn off SWT_0 */
        e_lis   %r4, 0xFC05
        e_or2i  %r4, 0x0000
        e_li    %r3, 0xC520
        e_stw   %r3, 0x10(%r4)          /* SWT_0.SR: first unlock key */
        e_li    %r3, 0xD928
        e_stw   %r3, 0x10(%r4)          /* SWT_0.SR: second unlock key */
        e_lis   %r3, 0xFF00
        e_or2i  %r3, 0x010A
        e_stw   %r3, 0(%r4)             /* SWT_0.CR: watchdog disabled */

/* 2. Flush and enable the BTB: BUCSR[BBFI, BPEN] */
        e_li    %r3, 0x201
        mtspr   1013, %r3
        se_isync

/* 3. Initialise the core registers */
        e_li    %r0, 0
        e_li    %r1, 0
        e_li    %r2, 0
        e_li    %r3, 0
        e_li    %r4, 0
        e_li    %r5, 0
        e_li    %r6, 0
        e_li    %r7, 0
        e_li    %r8, 0
        e_li    %r9, 0
        e_li    %r10, 0
        e_li    %r11, 0
        e_li    %r12, 0
        e_li    %r13, 0
        e_li    %r14, 0
        e_li    %r15, 0
        e_li    %r16, 0
        e_li    %r17, 0
        e_li    %r18, 0
        e_li    %r19, 0
        e_li    %r20, 0
        e_li    %r21, 0
        e_li    %r22, 0
        e_li    %r23, 0
        e_li    %r24, 0
        e_li    %r25, 0
        e_li    %r26, 0
        e_li    %r27, 0
        e_li    %r28, 0
        e_li    %r29, 0
        e_li    %r30, 0
        e_li    %r31, 0

        mtspr   1, %r1                  /* XER */
        mtcrf   0xFF, %r1
        mtctr   %r1
        mtspr   272, %r1                /* SPRG0 */
        mtspr   273, %r1                /* SPRG1 */
        mtspr   274, %r1                /* SPRG2 */
        mtspr   275, %r1                /* SPRG3 */
        mtspr   58, %r1                 /* CSRR0 */
        mtspr   59, %r1                 /* CSRR1 */
        mtspr   570, %r1                /* MCSRR0 */
        mtspr   571, %r1                /* MCSRR1 */
        mtspr   61, %r1                 /* DEAR */
        mtspr   63, %r1                 /* IVPR */
        mtspr   256, %r1                /* USPRG0 */
        mtspr   62, %r1                 /* ESR */
        mtspr   8, %r31                 /* LR */

/* 4a. Initialise the SRAM ECC, 128 bytes (32 GPRs) at a time */
        e_lis   %r5, __SRAM_SIZE@h
        e_or2i  %r5, __SRAM_SIZE@l
        e_srwi  %r5, %r5, 0x7
        mtctr   %r5
        e_lis   %r5, __SRAM_BASE_ADDR@h
        e_or2i  %r5, __SRAM_BASE_ADDR@l
sram_loop:
        e_stmw  %r0, 0(%r5)
        e_addi  %r5, %r5, 128
        e_bdnz  sram_loop

/* 4b. Initialise the local data memory (DMEM) ECC */
        e_lis   %r5, __LOCAL_DMEM_SIZE@h
        e_or2i  %r5, __LOCAL_DMEM_SIZE@l
        e_srwi  %r5, %r5, 0x7
        mtctr   %r5
        e_lis   %r5, __LOCAL_DMEM_BASE_ADDR@h
        e_or2i  %r5, __LOCAL_DMEM_BASE_ADDR@l
ldmem_loop:
        e_stmw  %r0, 0(%r5)
        e_addi  %r5, %r5, 128
        e_bdnz  ldmem_loop

/* 5a. Copy .data from flash to SRAM */
DATACOPY:
        e_lis   %r9, __DATA_SIZE@ha
        e_or2i  %r9, __DATA_SIZE@l
        e_cmp16i %r9, 0
        e_beq   SDATACOPY
        mtctr   %r9
        e_lis   %r10, __DATA_ROM_ADDR@h
        e_or2i  %r10, __DATA_ROM_ADDR@l
        e_subi  %r10, %r10, 1
        e_lis   %r5, __DATA_SRAM_ADDR@h
        e_or2i  %r5, __DATA_SRAM_ADDR@l
        e_subi  %r5, %r5, 1
        cmpw    %cr0, %r5, %r10
        e_beq   SDATACOPY               /* RAM build: .data is in place */
DATACPYLOOP:
        e_lbzu  %r4, 1(%r10)
        e_stbu  %r4, 1(%r5)
        e_bdnz  DATACPYLOOP

/* 5b. Copy .sdata from flash to SRAM */
SDATACOPY:
        e_lis   %r9, __SDATA_SIZE@ha
        e_or2i  %r9, __SDATA_SIZE@l
        e_cmp16i %r9, 0
        e_beq   ROMCPYEND
        mtctr   %r9
        e_lis   %r10, __SDATA_ROM_ADDR@h
        e_or2i  %r10, __SDATA_ROM_ADDR@l
        e_subi  %r10, %r10, 1
        e_lis   %r5, __SDATA_SRAM_ADDR@h
        e_or2i  %r5, __SDATA_SRAM_ADDR@l
        e_subi  %r5, %r5, 1
        cmpw    %cr0, %r5, %r10
        e_beq   ROMCPYEND
SDATACPYLOOP:
        e_lbzu  %r4, 1(%r10)
        e_stbu  %r4, 1(%r5)
        e_bdnz  SDATACPYLOOP
ROMCPYEND:

/* 6. Enable machine check interrupts: MSR[ME] */
        mfmsr   %r6
        e_or2i  %r6, 0x1000
        mtmsr   %r6

/* 7. Clear .bss */
bss_Init:
        e_lis   %r9, __BSS_SIZE@h
        e_or2i  %r9, __BSS_SIZE@l
        e_cmp16i %r9, 0
        e_beq   bss_Init_end
        mtctr   %r9
        e_lis   %r5, __BSS_START@h
        e_or2i  %r5, __BSS_START@l
        e_subi  %r5, %r5, 1
        e_lis   %r4, 0x0
bss_Init_loop:
        e_stbu  %r4, 1(%r5)
        e_bdnz  bss_Init_loop
bss_Init_end:

/* 8. Stack pointer and small data area bases */
        e_lis   %r1, __SP_INIT@h
        e_or2i  %r1, __SP_INIT@l
        e_lis   %r13, _SDA_BASE_@h
        e_or2i  %r13, _SDA_BASE_@l
        e_lis   %r2, _SDA2_BASE_@h
        e_or2i  %r2, _SDA2_BASE_@l
        e_stwu  %r0, -64(%r1)           /* terminate the stack (back chain 0) */

/* 9. Run the program (#[entry] exports it as main) */
        e_bl    main

        .globl  _fini
_fini:
        e_b     .
        .size   _start, . - _start
