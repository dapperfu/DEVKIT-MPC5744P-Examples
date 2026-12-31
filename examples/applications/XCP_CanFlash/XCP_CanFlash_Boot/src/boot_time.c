/*
 * boot_time.c - the bootloader's 10 ms tick. PIT_0 channel 0 counts the
 * 40 MHz peripheral clock down, without an interrupt.
 */
#include "MPC5744P.h"
#include "boot_time.h"
#include "led.h"

#define COUNTS_PER_TICK  400000UL

static uint32_t last;                  /* counter value at the last tick */
static uint32_t ticks;

void boot_time_init(void)
{
    PIT_0.MCR.B.MDIS = 0;
    PIT_0.TIMER[0].TCTRL.R = 0;
    PIT_0.TIMER[0].LDVAL.R = 0xFFFFFFFFUL;
    PIT_0.TIMER[0].TCTRL.B.TEN = 1;
    last = 0xFFFFFFFFUL;
}

uint32_t led_ticks(void)
{
    uint32_t elapsed = last - PIT_0.TIMER[0].CVAL.R;

    ticks += elapsed / COUNTS_PER_TICK;
    last -= (elapsed / COUNTS_PER_TICK) * COUNTS_PER_TICK;
    return ticks;
}
