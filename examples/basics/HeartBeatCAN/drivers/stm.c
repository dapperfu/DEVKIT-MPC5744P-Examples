/*
 * @file stm.c
 * @brief STM_0 counter and one-shot compare channel 0.
 *
 * Reference: MPC5744PRM
 * Revision: 6, 06/2016
 * Section: 42 System Timer Module (STM); 42.3.1 STM_CR p. 1275;
 *          42.3.3 STM_CCRn p. 1276; 42.3.4 STM_CIRn p. 1277;
 *          42.3.5 STM_CMPn p. 1277; 7.9.1 chip STM clock p. 225
 * Requirement: spec section 5.3
 * Rationale: A free-running counter plus one compare is the deadline
 *            interrupt. CPS = 0 keeps a 25 ns count at 40 MHz.
 * Verification: HBC-T011, HBC-T012
 */
#include "MPC5744P.h"

#include "stm.h"

/* CPS = 0, FRZ = 1, TEN = 1. */
#define STM_CR_RUN  0x00000003UL

void stm_start(void)
{
    STM_0.CR.R = 0UL;
    STM_0.CNT.R = 0UL;
    STM_0.CHANNEL[0].CCR.R = 0UL;
    STM_0.CHANNEL[0].CIR.R = 1UL;
    STM_0.CR.R = STM_CR_RUN;
}

uint32_t stm_now(void)
{
    return STM_0.CNT.R;
}

void stm_arm_compare(uint32_t compare)
{
    STM_0.CHANNEL[0].CCR.R = 0UL;
    STM_0.CHANNEL[0].CMP.R = compare;
    STM_0.CHANNEL[0].CIR.R = 1UL;
    STM_0.CHANNEL[0].CCR.B.CEN = 1U;
}

void stm_disarm_compare(void)
{
    STM_0.CHANNEL[0].CCR.R = 0UL;
}

void stm_clear_flag(void)
{
    STM_0.CHANNEL[0].CIR.R = 1UL;
}
