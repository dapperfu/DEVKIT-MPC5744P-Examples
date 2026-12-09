/*
 * main.c - board bring-up for Heartbeats.
 *
 * Startup has already initialised SRAM and disabled SWT0
 * (platform/MPC5744P/Startup_Code/startup.S). The FCCU is left at reset.
 * The checker core is not started.
 *
 * Implements: HB-SYS-003, HB-SYS-004, HB-LED-004
 */
#include "derivative.h"
#include "project.h"
#include "mode_entry.h"

/* On when the pad is 0. SCH-29333 sheet 9: common anode, cathode per colour. */
#define LED_RED_PIN      PC11
#define LED_GREEN_PIN    PC12
#define LED_BLUE_PIN     PC13
#define PROBE_RED_PIN    PA0
#define PROBE_GREEN_PIN  PA1
#define PROBE_BLUE_PIN   PA2
#define LED_OFF          1U

extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/* Implements: HB-LED-004, HB-LED-007 */
static void led_pins_off(void)
{
    SIUL2.GPDO[LED_RED_PIN].R = LED_OFF;
    SIUL2.GPDO[LED_GREEN_PIN].R = LED_OFF;
    SIUL2.GPDO[LED_BLUE_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_RED_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_GREEN_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_BLUE_PIN].R = LED_OFF;

    SIUL2.MSCR[LED_RED_PIN].B.OBE = 1;
    SIUL2.MSCR[LED_GREEN_PIN].B.OBE = 1;
    SIUL2.MSCR[LED_BLUE_PIN].B.OBE = 1;
    SIUL2.MSCR[PROBE_RED_PIN].B.OBE = 1;
    SIUL2.MSCR[PROBE_GREEN_PIN].B.OBE = 1;
    SIUL2.MSCR[PROBE_BLUE_PIN].B.OBE = 1;
}

/* PCTL takes effect at the mode change inside system160mhz().
 * PCTL30 is PIT_0. PCTL79 is FlexCAN_0 (MPC5744PRM Rev. 6, chapter 45). */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000U;
    MC_ME.RUN_PC[1].R = 0x000000FEU;
    MC_ME.PCTL30.B.RUN_CFG = 0x1;
    MC_ME.PCTL79.B.RUN_CFG = 0x1;
}

__attribute__((section(".text")))
int main(void)
{
    SetIVPR((unsigned int)&VTABLE);
    InitINTC();

    peri_clock_gating();
    system160mhz();
    led_pins_off();

    for (;;) {
    }

    return 0;
}
