/*
 * stm.c - STM_0 free-running counter on the IPS (PBRIDGE) clock.
 *
 * Implements: SQ-TIM-001
 * MPC5744PRM Rev. 6 chapter 45 (STM).
 */
#include "MPC5744P.h"

#include "sq_stm.h"

void sq_stm_init(void)
{
    STM_0.CR.R = 0U;              /* stop while programming */
    STM_0.CNT.R = 0U;
    /* TEN=1, FRZ=1, CPS=0 => count at IPS clock (40 MHz after system160mhz) */
    STM_0.CR.R = 0x00000003UL;
}

uint32_t sq_stm_now(void)
{
    return STM_0.CNT.R;
}
