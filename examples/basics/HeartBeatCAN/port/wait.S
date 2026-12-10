/*
 * hbc_wait: enable interrupts and wait for one, then disable them.
 * Called with interrupts disabled, from the idle tickless path.
 *
 * An interrupt taken after wrteei 1 returns to hbc_wait_insn. The STM
 * handler steps over that instruction, so a one-shot compare is not
 * lost. The encoding 0x7C00007C is the e200 "wait" instruction.
 */

    .globl  hbc_wait
    .globl  hbc_wait_insn

    .section .text.hbc_wait, "axv"
    .align 2

hbc_wait:
    wrteei  1
hbc_wait_insn:
    .long   0x7C00007C
    wrteei  0
    se_blr
