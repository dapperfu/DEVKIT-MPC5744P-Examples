/*
 * timer.c - PIT_0 channel 0 as a free-running 32-bit counter of the PBRIDGE
 * clock (40 MHz, 25 ns per tick). No interrupt is used.
 */
#include "board.h"
#include "hw_reg.h"

#define PIT_MCR_ON_FREEZE   0x00000001UL  /* module on; stops in debug mode */
#define PIT_TCTRL_ENABLE    0x00000001UL  /* TEN, no interrupt */
#define PIT_MAX_COUNT       0xFFFFFFFFUL

void timer_init(void)
{
    reg32_write(PIT0_MCR, PIT_MCR_ON_FREEZE);
    reg32_write(PIT0_LDVAL0, PIT_MAX_COUNT);
    reg32_write(PIT0_TCTRL0, PIT_TCTRL_ENABLE);
}

uint32_t timer_now(void)
{
    /* The channel counts down from PIT_MAX_COUNT and reloads at zero */
    return PIT_MAX_COUNT - reg32_read(PIT0_CVAL0);
}
