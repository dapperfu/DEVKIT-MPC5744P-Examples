/*
 * sq_clock.h - MOTC_CLK and peripheral clock gating for 20Square.
 * Implements: SQ-CLK-001, SQ-CLK-002
 */
#ifndef SQ_CLOCK_H
#define SQ_CLOCK_H

#include <stdint.h>

/* Gate FlexPWM_0/1 and PIT_0, call system160mhz(), then set MOTC_CLK
 * to 160 MHz (PLL0 PHI, AC0_DC0 DIV=0). Fills the programmed register
 * values for the UART banner / stats. */
void sq_clock_init(uint32_t *pll0dv_out, uint32_t *ac0_dc0_out,
                   uint32_t *motc_hz_out);

#endif /* SQ_CLOCK_H */
