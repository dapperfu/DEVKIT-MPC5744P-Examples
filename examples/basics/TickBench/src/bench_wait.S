/*
 * bench_wait: enable interrupts and wait for one (e200z4 "wait"), then
 * disable them again. Called with interrupts disabled.
 *
 * An interrupt taken right after "wrteei 1" returns to bench_wait_insn;
 * the handlers step over the wait in that case (bench_isr.c), so a wake-up
 * is never lost. The wait is written as its encoding, 0x7C00007C (X-form,
 * primary opcode 31, which VLE code may use), for assemblers that do not
 * know the mnemonic.
 */

    .globl  bench_wait
    .globl  bench_wait_insn

    .section .text.bench_wait, "axv"
    .align 2

bench_wait:
    wrteei  1
bench_wait_insn:
    .long   0x7C00007C              /* wait */
    wrteei  0
    se_blr
