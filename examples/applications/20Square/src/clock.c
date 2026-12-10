/*
 * clock.c - 160 MHz system clock plus 160 MHz MOTC_CLK for FlexPWM.
 *
 * Implements: SQ-CLK-001, SQ-CLK-002, SQ-LED-004
 *
 * MPC5744PRM Rev. 6:
 *   59.3 MC_ME peripheral control (PCTL30 PIT_0, PCTL126 ADC_1, PCTL144
 *        PWM_1, PCTL255 PWM_0)
 *   58.x MC_CGM AC0_SC / AC0_DC0 for MOTC_CLK
 *
 * system160mhz() (Hello_World_FreeRTOS mode_entry.c) programs the PLLs and
 * PBRIDGE = system/4. It does not enable MOTC_CLK; that is done here the
 * same way as SGEN_FlexPWM_MPC5744P (PLL0 on aux clock 0, DIV=0).
 */
#include "MPC5744P.h"
#include "mode_entry.h"

#include "sq_clock.h"
#include "sq_config.h"

void sq_clock_init(uint32_t *pll0dv_out, uint32_t *ac0_dc0_out,
                   uint32_t *motc_hz_out)
{
    MC_ME.RUN_PC[0].R = 0x00000000UL;
    MC_ME.RUN_PC[1].R = 0x000000FEUL;  /* on in every RUN mode */

    MC_ME.PCTL30.B.RUN_CFG = 0x1U;     /* PIT_0 */
    MC_ME.PCTL126.B.RUN_CFG = 0x1U;    /* ADC_1: the potentiometer */
    MC_ME.PCTL144.B.RUN_CFG = 0x1U;    /* FlexPWM_1 */
    MC_ME.PCTL255.B.RUN_CFG = 0x1U;    /* FlexPWM_0 */

    system160mhz();

    /* MOTC_CLK: select PLL0 PHI, enable divider, DIV field 0 => /1 */
    MC_CGM.AC0_SC.R = 0x02000000UL;    /* SELCTL = PLL0 */
    MC_CGM.AC0_DC0.R = 0x80000000UL;   /* DE=1, DIV=0 */

    if (pll0dv_out != 0) {
        *pll0dv_out = PLLDIG.PLL0DV.R;
    }
    if (ac0_dc0_out != 0) {
        *ac0_dc0_out = MC_CGM.AC0_DC0.R;
    }
    if (motc_hz_out != 0) {
        *motc_hz_out = SQ_MOTC_CLOCK_HZ;
    }
}
