/*
 * flexpwm.c - six FlexPWM submodules, ten autonomous outputs.
 *
 * Implements: SQ-PWM-001 .. SQ-PWM-005
 *
 * Edge-aligned, independent A/B, PRSC=0, no dead time, no interrupts, no
 * DMA. Faults ignored (DISMAP=0, FCTRL cleared). One LDOK then one RUN per
 * instance. Software does not touch FlexPWM after return.
 *
 * MPC5744PRM Rev. 6 chapter 40.
 */
#include "MPC5744P.h"

#include "sq_config.h"
#include "sq_flexpwm.h"
#include "sq_flexpwm_math.h"

/* Pad word: OBE=1, SRC=3, SSS in low nibble. Matches SGEN 0x02800000|SSS. */
#define SQ_MSCR_PWM(sss)  (0x02800000UL | (uint32_t)(sss))

static void submodule_ab(volatile struct FlexPWM_tag *pwm, uint8_t sm,
                         uint16_t period_counts, uint16_t duty_a,
                         uint16_t duty_b)
{
    sq_pwm_vals_t v = sq_pwm_edge_aligned(period_counts, duty_a, duty_b);

    pwm->SUB[sm].CTRL1.R = 0x0400U;           /* FULL reload, PRSC=0 */
    pwm->SUB[sm].CTRL2.R = 0x2000U;           /* INDEP */
    pwm->SUB[sm].DTCNT0.R = 0U;
    pwm->SUB[sm].DTCNT1.R = 0U;
    pwm->SUB[sm].INIT.R = v.init;
    pwm->SUB[sm].VAL0.R = 0U;
    pwm->SUB[sm].VAL1.R = v.val1;
    pwm->SUB[sm].VAL2.R = v.val2;
    pwm->SUB[sm].VAL3.R = v.val3;
    pwm->SUB[sm].VAL4.R = v.val4;
    pwm->SUB[sm].VAL5.R = v.val5;
    pwm->SUB[sm].INTEN.R = 0U;
    pwm->SUB[sm].DMAEN.R = 0U;
    pwm->SUB[sm].DISMAP.R = 0U;
}

static void submodule_b_only(volatile struct FlexPWM_tag *pwm, uint8_t sm,
                             uint16_t period_counts, uint16_t duty_b)
{
    /* A duty unused; A output stays disabled in OUTEN. */
    submodule_ab(pwm, sm, period_counts, 50U, duty_b);
}

void sq_flexpwm_init(void)
{
    /* Pads */
    SIUL2.MSCR[SQ_PWM01_PAD].R = SQ_MSCR_PWM(SQ_PWM01_SSS);
    SIUL2.MSCR[SQ_PWM02_PAD].R = SQ_MSCR_PWM(SQ_PWM02_SSS);
    SIUL2.MSCR[SQ_PWM03_PAD].R = SQ_MSCR_PWM(SQ_PWM03_SSS);
    SIUL2.MSCR[SQ_PWM04_PAD].R = SQ_MSCR_PWM(SQ_PWM04_SSS);
    SIUL2.MSCR[SQ_PWM05_PAD].R = SQ_MSCR_PWM(SQ_PWM05_SSS);
    SIUL2.MSCR[SQ_PWM06_PAD].R = SQ_MSCR_PWM(SQ_PWM06_SSS);
    SIUL2.MSCR[SQ_PWM07_PAD].R = SQ_MSCR_PWM(SQ_PWM07_SSS);
    SIUL2.MSCR[SQ_PWM08_PAD].R = SQ_MSCR_PWM(SQ_PWM08_SSS);
    SIUL2.MSCR[SQ_PWM09_PAD].R = SQ_MSCR_PWM(SQ_PWM09_SSS);
    SIUL2.MSCR[SQ_PWM10_PAD].R = SQ_MSCR_PWM(SQ_PWM10_SSS);

    /* FlexPWM_0: SM0..3 A+B */
    FlexPWM_0.FCTRL.R = 0U;
    FlexPWM_0.FSTS.R = 0xFFFFU;
    submodule_ab(&FlexPWM_0, 0U, SQ_PWM_COUNTS_4MHZ, 50U, 25U);
    submodule_ab(&FlexPWM_0, 1U, SQ_PWM_COUNTS_2MHZ, 50U, 25U);
    submodule_ab(&FlexPWM_0, 2U, SQ_PWM_COUNTS_1MHZ, 50U, 25U);
    submodule_ab(&FlexPWM_0, 3U, SQ_PWM_COUNTS_500KHZ, 50U, 25U);
    /* OUTEN: A bits 8..11, B bits 4..7 for SM0..3 */
    FlexPWM_0.OUTEN.R = 0x0FF0U;
    FlexPWM_0.MCTRL.B.LDOK = 0x0FU;

    /* FlexPWM_1: SM0 B and SM2 B only */
    FlexPWM_1.FCTRL.R = 0U;
    FlexPWM_1.FSTS.R = 0xFFFFU;
    submodule_b_only(&FlexPWM_1, 0U, SQ_PWM_COUNTS_250KHZ, 50U);
    submodule_b_only(&FlexPWM_1, 2U, SQ_PWM_COUNTS_125KHZ, 50U);
    /* B0 bit 4, B2 bit 6 */
    FlexPWM_1.OUTEN.R = 0x0050U;
    FlexPWM_1.MCTRL.B.LDOK = 0x05U;

    /* Synchronised start within each instance; skew between instances is
     * the gap between these two writes and is measured externally. */
    FlexPWM_0.MCTRL.B.RUN = 0x0FU;
    FlexPWM_1.MCTRL.B.RUN = 0x05U;
}

uint32_t sq_flexpwm_running(void)
{
    uint32_t r0 = (uint32_t)FlexPWM_0.MCTRL.B.RUN;
    uint32_t r1 = (uint32_t)FlexPWM_1.MCTRL.B.RUN;
    return ((r0 & 0x0FU) == 0x0FU && (r1 & 0x05U) == 0x05U) ? 1U : 0U;
}
