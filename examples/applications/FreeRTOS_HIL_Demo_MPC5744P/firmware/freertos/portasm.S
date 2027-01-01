/*
 * FreeRTOS port for the MPC5744P (e200z4251n3 core, VLE only): external
 * interrupt entry (IVOR4, INTC in software vector mode) and context restore.
 *
 * That of FreeRTOS_XCP_MPC5744P, with vPortWait for the tickless idle.
 *
 * This file takes the place of intc_sw_handlers.S of the other examples.
 * Handlers run with interrupts disabled, on the start-up stack.
 *
 * Context saved on the task's stack (offsets from r1, 0xA0 bytes):
 *   0x00  back chain
 *   0x04  LR save word for the functions called from here
 *   0x08  SRR0, SRR1
 *   0x10  CR, LR, CTR, XER
 *   0x20  r0, r3..r12
 *   0x4C  r14..r31
 * r2 and r13 are the small data bases, the same for every task. port.c
 * (pxPortInitialiseStack) builds the same layout.
 */

    .globl  IVOR4_Handler
    .globl  vPortRestoreContext
    .extern pxCurrentTCB
    .extern ulPortYieldRequired
    .extern vTaskSwitchContext
    .extern __SP_INIT

    .equ  INTC_IACKR, 0xfc040020    /* Interrupt Acknowledge Register */
    .equ  INTC_EOIR,  0xfc040030    /* End Of Interrupt Register */
    .equ  CTX_SIZE,   0xA0

    .section .text.IVOR4_Handler, "axv"
    .align 4

IVOR4_Handler:
    /* Save the context of the interrupted task on its stack */
    e_add16i    %r1, %r1, -CTX_SIZE     /* e_stwu reaches 128 bytes only */
    e_stmvgprw  0x20 (%r1)              /* r0, r3..r12 */
    e_add16i    %r3, %r1, CTX_SIZE
    se_stw      %r3, 0 (%r1)            /* back chain */
    e_stmvsrrw  0x08 (%r1)              /* SRR0, SRR1 */
    e_stmvsprw  0x10 (%r1)              /* CR, LR, CTR, XER */
    e_stmw      %r14, 0x4C (%r1)        /* r14..r31 */

    /* pxCurrentTCB->pxTopOfStack = r1 */
    e_lis       %r3, pxCurrentTCB@h
    e_or2i      %r3, pxCurrentTCB@l
    se_lwz      %r3, 0 (%r3)
    se_stw      %r1, 0 (%r3)

    /* Interrupted just before the "wait" of vPortWait: step over it */
    e_lis       %r3, vPortWaitInsn@h
    e_or2i      %r3, vPortWaitInsn@l
    se_lwz      %r4, 8 (%r1)            /* SRR0 */
    se_cmpl     %r4, %r3
    se_bne      1f
    se_addi     %r4, 4
    se_stw      %r4, 8 (%r1)
1:

    /* Run the handler on the start-up stack, which main() no longer uses */
    e_lis       %r1, __SP_INIT@h
    e_or2i      %r1, __SP_INIT@l
    e_add16i    %r1, %r1, -16
    se_li       %r3, 0
    se_stw      %r3, 0 (%r1)            /* null back chain */

    /* Reading IACKR acknowledges the interrupt and gives the address of its
       entry in the vector table */
    e_lis       %r3, INTC_IACKR@ha
    e_lwz       %r3, INTC_IACKR@l (%r3)
    se_lwz      %r3, 0 (%r3)
    se_mtlr     %r3
    se_blrl                             /* call the C handler */

    /* End of interrupt */
    mbar                                /* flag clearing done before EOIR */
    se_li       %r4, 0
    e_lis       %r3, INTC_EOIR@ha
    e_stw       %r4, INTC_EOIR@l (%r3)

    /* Switch to another task if the handler asked for it */
    e_lis       %r3, ulPortYieldRequired@h
    e_or2i      %r3, ulPortYieldRequired@l
    se_lwz      %r4, 0 (%r3)
    se_cmpi     %r4, 0
    se_beq      vPortRestoreContext
    se_li       %r4, 0
    se_stw      %r4, 0 (%r3)
    e_bl        vTaskSwitchContext

    /* Load the context of pxCurrentTCB and return into that task.
       xPortStartScheduler branches here to start the first task. */
vPortRestoreContext:
    e_lis       %r3, pxCurrentTCB@h
    e_or2i      %r3, pxCurrentTCB@l
    se_lwz      %r3, 0 (%r3)
    se_lwz      %r1, 0 (%r3)            /* r1 = pxCurrentTCB->pxTopOfStack */
    e_lmw       %r14, 0x4C (%r1)
    e_lmvgprw   0x20 (%r1)
    e_lmvsprw   0x10 (%r1)
    e_lmvsrrw   0x08 (%r1)
    e_add16i    %r1, %r1, CTX_SIZE
    se_rfi

/* void vPortWait(void): enable interrupts, wait for one, disable them again.
   The wait is written as its encoding for assemblers without the mnemonic. */
    .globl  vPortWait
    .section .text.vPortWait, "axv"
    .align 2
vPortWait:
    wrteei      1
vPortWaitInsn:
    .long       0x7C00007C              /* wait */
    wrteei      0
    se_blr
