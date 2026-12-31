/*
 * boot_vectors.S - the bootloader's exception table, a flash read that
 * survives an ECC error, and the jump to the application.
 *
 * The bootloader runs with interrupts disabled. A flash block whose erase or
 * programming was cut off (power loss) can hold data with an uncorrectable
 * ECC error. Reading it raises a machine check. flash_load32 turns that into
 * a return value, so that such a block never stops the bootloader. Any other
 * exception resets the chip.
 */

    .equ  MC_ME_MCTL, 0xFFFB8004

    .section .core_exceptions_table, "ax"
    .globl   boot_vectors

    .align 8
boot_vectors:
    e_b   unexpected                 ;# IVOR0  critical input
    .align 4
    e_b   machine_check              ;# IVOR1  machine check
    .align 4
    e_b   unexpected                 ;# IVOR2  data storage
    .align 4
    e_b   unexpected                 ;# IVOR3  instruction storage
    .align 4
    e_b   unexpected                 ;# IVOR4  external input
    .align 4
    e_b   unexpected                 ;# IVOR5  alignment
    .align 4
    e_b   unexpected                 ;# IVOR6  program
    .align 4
    e_b   unexpected                 ;# IVOR7  floating point unavailable
    .align 4
    e_b   unexpected                 ;# IVOR8  system call
    .align 4
    e_b   unexpected                 ;# IVOR9
    .align 4
    e_b   unexpected                 ;# IVOR10 decrementer
    .align 4
    e_b   unexpected                 ;# IVOR11 fixed interval timer
    .align 4
    e_b   unexpected                 ;# IVOR12 watchdog
    .align 4
    e_b   unexpected                 ;# IVOR13
    .align 4
    e_b   unexpected                 ;# IVOR14
    .align 4
    e_b   unexpected                 ;# IVOR15 debug

;# Uses r7 to r10 and CR0, which flash_load32 may change as well
    .align 4
machine_check:
    mfspr    %r7, 570                 ;# MCSRR0: where it happened
    e_lis    %r8, guarded_start@h
    e_or2i   %r8, guarded_start@l
    e_lis    %r9, guarded_end@h
    e_or2i   %r9, guarded_end@l
    cmplw    %cr0, %r7, %r8
    e_blt    unexpected
    cmplw    %cr0, %r7, %r9
    e_bgt    unexpected
    e_lis    %r7, guarded_fail@h
    e_or2i   %r7, guarded_fail@l
    mtspr    570, %r7                 ;# return to guarded_fail
    mfspr    %r7, 572                 ;# MCSR: write 1 to clear
    mtspr    572, %r7
    se_rfmci

unexpected:                           ;# functional reset through MC_ME
    e_lis    %r7, MC_ME_MCTL@h
    e_or2i   %r7, MC_ME_MCTL@l
    e_li     %r8, 0x5AF0
    e_stw    %r8, 0(%r7)
    e_lis    %r8, 0
    e_or2i   %r8, 0xA50F
    e_stw    %r8, 0(%r7)
    e_b      .

    .section .text.flash_load32, "ax"

;# int flash_load32(uint32_t addr, uint32_t *value)
;# Returns 0, or -1 when the word cannot be read.
    .globl   flash_load32
    .align 2
flash_load32:
    msync
guarded_start:
    e_lwz    %r6, 0(%r3)
    msync                             ;# the machine check comes before this ends
    se_isync
guarded_end:
    e_stw    %r6, 0(%r4)
    e_li     %r3, 0
    se_blr
guarded_fail:
    e_li     %r3, -1
    se_blr

    .section .text.jump_to, "ax"

;# void jump_to(uint32_t entry)
    .globl   jump_to
    .align 2
jump_to:
    wrteei   0
    mtctr    %r3
    msync
    se_isync
    se_bctr
