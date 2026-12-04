/*
 * clock.c - System clock of 160 MHz from the 40 MHz crystal of the
 * DEVKIT-MPC5744P, and the clocks of the two peripherals the benchmark uses.
 *
 * The sequence and the values are those of mode_entry.c in the other
 * MPC5744P examples (system160mhz), written as whole registers.
 */
#include "board.h"
#include "hw_reg.h"

void clock_init(void)
{
    /* Peripheral clocks: configuration 0 off, configuration 1 on in every
     * run mode; PIT_0 and LINFlexD_1 use configuration 1 */
    reg32_write(MC_ME_RUN_PC0, 0x00000000UL);
    reg32_write(MC_ME_RUN_PC1, 0x000000FEUL);
    reg8_write(MC_ME_PCTL30, 0x01U);
    reg8_write(MC_ME_PCTL91, 0x01U);

    /* PBRIDGE clock = system clock / 4, divider enabled */
    reg32_write(MC_CGM_SC_DC0, 0x80030000UL);

    /* PLL0 input: 40 MHz crystal. PLL1 input: PLL0 PHI1. */
    reg32_write(MC_CGM_AC3_SC, 0x01000000UL);
    reg32_write(MC_CGM_AC4_SC, 0x03000000UL);

    /* PLL1 first, while PLL0 is off: MFD 10, RFDPHI 10 (PLL0 frequency) */
    reg32_write(PLLDIG_PLL1DV, 0x000A000AUL);
    /* PLL0: 40 MHz / PREDIV 1 * MFD 16 / RFDPHI 4 = 160 MHz; RFDPHI1 4 */
    reg32_write(PLLDIG_PLL0DV, 0x20041010UL);

    /* DRUN mode: crystal and both PLLs on, system clock from PLL0. Enter it
     * with the key and the inverted key, then wait for the transition. */
    reg32_write(MC_ME_DRUN_MC, 0x00130072UL);
    reg32_write(MC_ME_MCTL, 0x30005AF0UL);
    reg32_write(MC_ME_MCTL, 0x3000A50FUL);
    while ((reg32_read(MC_ME_GS) & MC_ME_GS_S_MTRANS) != 0UL)
    {
        /* wait */
    }
}
