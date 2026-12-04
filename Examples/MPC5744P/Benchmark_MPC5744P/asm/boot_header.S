/*
 * boot_header.S - Boot header of a flash build: the reset configuration
 * halfword (RCHW) with the boot identifier 0x5A, and the reset vector.
 *
 * RCHW bit 0x0100 tells the boot code that the program is VLE code. It is
 * clear in a Book E build (VLE=0), which the MPC5744P itself cannot run.
 */
#ifdef START_FROM_FLASH

#ifdef __VLE__
#define RCHW_VALUE  0x015A0000
#else
#define RCHW_VALUE  0x005A0000
#endif

        .section .rchw, "a"
        .long   RCHW_VALUE

        .section .cpu0_reset_vector, "a"
        .long   _start

#endif /* START_FROM_FLASH */
