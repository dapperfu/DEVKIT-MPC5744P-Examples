/*
 * boot_header.S - Boot header of a flash build: the reset configuration
 * halfword (RCHW) with the boot identifier 0x5A, and the reset vector.
 *
 * RCHW bit 0x0100 tells the boot code that the program is VLE code, the
 * only code the MPC5744P runs.
 */
#ifdef START_FROM_FLASH

        .section .rchw, "a"
        .long   0x015A0000

        .section .cpu0_reset_vector, "a"
        .long   _start

#endif /* START_FROM_FLASH */
