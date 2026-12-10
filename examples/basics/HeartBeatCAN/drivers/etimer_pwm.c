/*
 * @file etimer_pwm.c
 * @brief Hardware PWM for the green LED.
 *
 * Reference: MPC5744PRM
 * Revision: 6, 06/2016
 * Section: 39 Enhanced Motor Control Timer (eTimer), p. 1090;
 *          39.3.8 CTRL1 p. 1096; 39.3.9 CTRL2 p. 1099
 * Requirement: spec section 7.3
 * Rationale: The 20 kHz carrier is the timer counter and two compares.
 *            The core writes the duty and does not service the carrier.
 *            system160mhz() does not program MOTC, so main selects PLL0
 *            on auxiliary clock 0 before this runs. 160 MHz / 20 kHz
 *            is 8000 counts, which fits the 16-bit counter.
 * Verification: HBC-T008, HBC-T009
 *
 * Pin: MPC5744PRMAD Rev. 2 Table 2-5, printed p. 45. PC12 MSCR[44]
 * SSS 0001 is ETC5, eTimer_0 channel 5. FlexPWM is not an alternate
 * function of this pad. The LED is active low, SCH-29333 Rev. E1 sheet 9.
 */
#include "MPC5744P.h"

#include "board_config.h"
#include "etimer_pwm.h"

/* CNTMODE = 001 (count rising edges), PRISRC = 11000 (MOTC / 1), LENGTH = 1. */
#define ETIMER_CTRL1_PWM    0x3840U
/* OEN, OPS (invert), OUTMODE = 1000b (set on COMP1, clear on COMP2). */
#define ETIMER_CTRL2_PWM    0x8028U
/* DBGEN = 01: stop the counter while the debugger halts the core. */
#define ETIMER_CTRL3_DBG    0x0001U
/* CLC2 = 100b: load COMP2 from CMPLD2 when COMP1 matches. */
#define ETIMER_CCCTRL_LOAD  0x8000U

void etimer_pwm_init(void)
{
    SIUL2.MSCR[BOARD_PAD_GREEN].B.SSS = BOARD_GREEN_SSS_ETIMER;
    SIUL2.MSCR[BOARD_PAD_GREEN].B.OBE = 1U;
    SIUL2.MSCR[BOARD_PAD_GREEN].B.SRC = 3U;

    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].CTRL1.R = 0U;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].LOAD.R = 0U;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].COMP1.R = (uint16_t)HBC_PWM_PERIOD;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].CMPLD1.R = (uint16_t)HBC_PWM_PERIOD;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].COMP2.R = 0U;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].CMPLD2.R = 0U;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].CCCTRL.R = ETIMER_CCCTRL_LOAD;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].INTDMA.R = 0U;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].CTRL2.R = ETIMER_CTRL2_PWM;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].CTRL3.R = ETIMER_CTRL3_DBG;
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].CTRL1.R = ETIMER_CTRL1_PWM;
    ETIMER_0.ENBL.R = (uint16_t)(1U << BOARD_ETIMER_CHANNEL);
}

void etimer_pwm_set_duty(uint16_t duty)
{
    uint16_t compare;

    compare = duty;
    if (compare >= (uint16_t)HBC_PWM_PERIOD) {
        compare = (uint16_t)(HBC_PWM_PERIOD - 1U);
    }
    ETIMER_0.CH[BOARD_ETIMER_CHANNEL].CMPLD2.R = compare;
}
