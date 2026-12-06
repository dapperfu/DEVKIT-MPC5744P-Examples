/* Core interrupt vectors, the INTC external input handler and the boot
 * header of the MPC5744P (e200z4251n3, VLE).
 *
 * Core exception table (VTABLE). The e200z4251n3 has no IVORs: interrupt n
 * vectors to IVPR[0:23] + 16*n (MPC5744P RM 15.8.5), so VTABLE is 4 KiB
 * aligned (link.x) and every entry is 16 bytes. As in the C examples'
 * Vector.c:
 *
 *   - IVOR4 (external input) goes to the INTC software vector mode handler
 *   - IVOR8 (system call) is "se_illegal; se_rfi" for semihosting
 *   - every other entry branches to IVORn_Target
 *
 * link.x sets IVORn_Target to the entry itself (an endless loop, as in
 * Vector.c) unless the program defines the handler of that interrupt with
 * #[exception]; then IVORn_Target is a trampoline here that saves the
 * volatile registers, calls the handler and returns with the instruction of
 * the interrupt's class (se_rfi, se_rfci or se_rfmci).
 */

        .section .core_exceptions_table, "axv"
        .align  4
        .globl  VTABLE
VTABLE:
        .globl  IVOR0_Vector
IVOR0_Vector:                           /* 0x00 critical input */
        e_b     IVOR0_Target
        .align  4
        .globl  IVOR1_Vector
IVOR1_Vector:                           /* 0x10 machine check */
        e_b     IVOR1_Target
        .align  4
        .globl  IVOR2_Vector
IVOR2_Vector:                           /* 0x20 data storage */
        e_b     IVOR2_Target
        .align  4
        .globl  IVOR3_Vector
IVOR3_Vector:                           /* 0x30 instruction storage */
        e_b     IVOR3_Target
        .align  4
        .globl  IVOR4_Vector
IVOR4_Vector:                           /* 0x40 external input (INTC) */
        e_b     IVOR4_Handler
        .align  4
        .globl  IVOR5_Vector
IVOR5_Vector:                           /* 0x50 alignment */
        e_b     IVOR5_Target
        .align  4
        .globl  IVOR6_Vector
IVOR6_Vector:                           /* 0x60 program */
        e_b     IVOR6_Target
        .align  4
        .globl  IVOR7_Vector
IVOR7_Vector:                           /* 0x70 performance monitor */
        e_b     IVOR7_Target
        .align  4
        .globl  IVOR8_Vector
IVOR8_Vector:                           /* 0x80 system call: semihosting */
        se_illegal
        se_rfi
        .align  4
        .globl  IVOR9_Vector
IVOR9_Vector:                           /* 0x90 debug */
        e_b     IVOR9_Target
        .align  4
        .globl  IVOR10_Vector
IVOR10_Vector:                          /* 0xA0 embedded FP data */
        e_b     IVOR10_Target
        .align  4
        .globl  IVOR11_Vector
IVOR11_Vector:                          /* 0xB0 embedded FP round */
        e_b     IVOR11_Target
        .align  4
        .globl  IVOR12_Vector
IVOR12_Vector:
        e_b     IVOR12_Vector
        .align  4
        .globl  IVOR13_Vector
IVOR13_Vector:
        e_b     IVOR13_Vector
        .align  4
        .globl  IVOR14_Vector
IVOR14_Vector:
        e_b     IVOR14_Vector
        .align  4
        .globl  IVOR15_Vector
IVOR15_Vector:
        e_b     IVOR15_Vector


/* External input in INTC software vector mode, unchanged from the C
 * examples' intc_sw_handlers.S: save SRR0/1 and the volatile registers,
 * read the ISR address from INTC_IACKR0 (which points into the INTC vector
 * table), re-enable MSR[EE] so higher priority requests can nest, call the
 * ISR, then write INTC_EOIR0 and return.
 */
        .equ    INTC_IACKR, 0xfc040020
        .equ    INTC_EOIR,  0xfc040030

        .section .text.IVOR4_Handler, "axv"
        .align  4
        .globl  IVOR4_Handler
        .type   IVOR4_Handler, @function
IVOR4_Handler:
        e_stwu      %r1, -0x50(%r1)     /* stack frame and back chain */
        e_stmvsrrw  0x0c(%r1)           /* SRR0/1, before enabling MSR[EE] */
        se_stw      %r3, 0x08(%r1)
        e_lis       %r3, INTC_IACKR@ha
        e_lwz       %r3, INTC_IACKR@l(%r3)  /* vector table entry address */
        wrteei      1                   /* allow nesting */
        se_lwz      %r3, 0x0(%r3)       /* ISR address */
        e_stmvsprw  0x14(%r1)           /* CR, LR, CTR, XER */
        se_mtLR     %r3
        e_stmvgprw  0x24(%r1)           /* r0, r3-r12 */
        se_blrl                         /* call the ISR */
        e_lmvsprw   0x14(%r1)
        e_lmvgprw   0x24(%r1)
        e_lis       %r3, INTC_EOIR@ha
        mbar                            /* the ISR's flag clear has completed */
        wrteei      0
        e_stw       %r3, INTC_EOIR@l(%r3)   /* end of interrupt */
        se_lwz      %r3, 0x08(%r1)
        e_lmvsrrw   0x0c(%r1)
        e_add16i    %r1, %r1, 0x50
        se_rfi
        .size   IVOR4_Handler, . - IVOR4_Handler


/* Trampoline from a core interrupt vector to an #[exception] handler. The
 * register save area is that of the C examples' machine check handler
 * (custom_handlers.S, IVOR1_Handler), including setting MSR[SPV] before
 * calling compiled code.
 */
        .macro  TRAMPOLINE ivor, handler, return
        .weak   \handler
        .section .text.__e200_trampoline_\ivor, "axv"
        .align  2
        .globl  __e200_trampoline_\ivor
        .type   __e200_trampoline_\ivor, @function
__e200_trampoline_\ivor:
        e_stwu   %r1, -0x50(%r1)
        se_stw   %r0, 0x20(%r1)
        se_mfctr %r0
        se_stw   %r0, 0x10(%r1)
        mfxer    %r0
        se_stw   %r0, 0x14(%r1)
        mfcr     %r0
        se_stw   %r0, 0x18(%r1)
        se_mflr  %r0
        se_stw   %r0, 0x1C(%r1)
        se_stw   %r3, 0x24(%r1)
        se_stw   %r4, 0x28(%r1)
        se_stw   %r5, 0x2C(%r1)
        se_stw   %r6, 0x30(%r1)
        se_stw   %r7, 0x34(%r1)
        e_stw    %r8, 0x38(%r1)
        e_stw    %r9, 0x3C(%r1)
        e_stw    %r10, 0x40(%r1)
        e_stw    %r11, 0x44(%r1)
        e_stw    %r12, 0x48(%r1)
        mfmsr    %r0
        e_or2is  %r0, 0x0200
        mtmsr    %r0
        e_lis    %r0, \handler@h
        e_or2i   %r0, \handler@l
        mtlr     %r0
        se_blrl
        se_lwz   %r3, 0x24(%r1)
        se_lwz   %r4, 0x28(%r1)
        se_lwz   %r5, 0x2C(%r1)
        se_lwz   %r6, 0x30(%r1)
        se_lwz   %r7, 0x34(%r1)
        e_lwz    %r8, 0x38(%r1)
        e_lwz    %r9, 0x3C(%r1)
        e_lwz    %r10, 0x40(%r1)
        e_lwz    %r11, 0x44(%r1)
        e_lwz    %r12, 0x48(%r1)
        se_lwz   %r0, 0x10(%r1)
        se_mtctr %r0
        se_lwz   %r0, 0x14(%r1)
        mtxer    %r0
        se_lwz   %r0, 0x18(%r1)
        mtcr     %r0
        se_lwz   %r0, 0x1C(%r1)
        se_mtlr  %r0
        se_lwz   %r0, 0x20(%r1)
        e_add16i %r1, %r1, 0x50
        \return
        .size   __e200_trampoline_\ivor, . - __e200_trampoline_\ivor
        .endm

        TRAMPOLINE 0,  CriticalInput,      se_rfci
        TRAMPOLINE 1,  MachineCheck,       se_rfmci
        TRAMPOLINE 2,  DataStorage,        se_rfi
        TRAMPOLINE 3,  InstructionStorage, se_rfi
        TRAMPOLINE 5,  Alignment,          se_rfi
        TRAMPOLINE 6,  Program,            se_rfi
        TRAMPOLINE 7,  PerformanceMonitor, se_rfi
        TRAMPOLINE 9,  Debug,              se_rfci
        TRAMPOLINE 10, EfpData,            se_rfi
        TRAMPOLINE 11, EfpRound,           se_rfi


#ifdef START_FROM_FLASH
/* Boot header (MPC5744P RM 56.4.5, Table 5-4; the C examples' flashrchw.c).
 * The SSCM boots the block at 0x00FA0000 when its reset configuration
 * half word has BOOT_ID 0x5A, with the VLE flag set, and starts the core at
 * the address in the next word.
 */
        .section .rchw, "a"
        .align  2
        .globl  __RCHW
__RCHW:
        .long   0x015A0000              /* VLE_ENABLE | MPC57xx_ID */

        .section .cpu0_reset_vector, "a"
        .align  2
        .globl  __RESET_VECTOR
__RESET_VECTOR:
        .long   _start
#endif
