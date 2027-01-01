/*
 * ctu.c - CTU_0 in triggered mode: OUT_TRIG0 of FlexPWM_0 submodule 2 is the
 * master reload, trigger 0 runs one ADC_0 conversion into FIFO 0.
 *
 * The trigger stays inside the chip. CTU_0 EXT_IN has two pins: PC13, the
 * blue LED, and PC15, which J180 routes to a FlexRay transceiver. PC14
 * (J2-04) is EXT_TGR, an output. MPC5744PRM Tables 4-7 and 7-26.
 * Implements: HIL-SRS-007
 */
#include "MPC5744P.h"
#include "board_config.h"
#include "pit.h"
#include "ctu.h"

#define TGSISR_I3_RE    (1UL << 6)
#define THCR_T0_ADC     0x00000041UL    /* T0_E, T0_ADCE */
#define CLR_LC          0x4000U         /* first command of the next list */
#define CR_LOAD         0x000BU         /* FGRE, GRE, TGSISR_RE */
#define CR_MRS          0x0004U
#define IR_MRS_IE       0x0002U
#define FCR_OF_EN0      0x00000004UL
#define FST_EMP0        0x00000002UL
#define EFR_BAD         0x202FU         /* LIST_BE, ADC_OE, MRS_O, ICE .. */

ctu_stat_t ctu_stat;

/* Counting starts at a trigger, so that no conversion counts whose trigger
 * came before. To end, stop the trigger first and ctu_stop() a little later. */
typedef enum { IDLE, STARTING, COUNTING } phase_t;
static volatile phase_t phase;

void ctu_start(uint16_t delay)
{
    uint32_t i;

    CTU_0.IR.R = 0U;
    CTU_0.TGSISR.R = TGSISR_I3_RE;
    CTU_0.TGSCR.R = 0U;                 /* triggered mode, divide by 1 */
    CTU_0.TGSCRR.R = 0U;
    CTU_0.TGSCCR.R = (uint16_t)(delay + 1000U);
    CTU_0.TCR[0].R = delay;
    for (i = 1U; i < 8U; i++) {
        CTU_0.TCR[i].R = 0xFFFFU;       /* beyond TGSCCR: never */
    }
    CTU_0.CLCR1.R = 0U;
    CTU_0.CLCR2.R = 0U;
    CTU_0.THCR1.R = THCR_T0_ADC;
    CTU_0.THCR2.R = 0U;
    CTU_0.CLR[0].A.R = ADC_CH_FIRST;      /* ADC_0, single, FIFO 0 */
    CTU_0.CLR[1].A.R = CLR_LC;
    CTU_0.FTH.R = 0U;
    CTU_0.FCR.R = FCR_OF_EN0;           /* any word */
    CTU_0.CR.R = CR_LOAD;
    CTU_0.CR.R = 0x0002U | CR_MRS;      /* GRE: load the buffers now */
    while ((CTU_0.FST.R & FST_EMP0) == 0U) {
        (void)CTU_0.FR[0].R;
    }
    CTU_0.EFR.R = 0xFFFFU;
    CTU_0.IFR.R = 0xFFFFU;
    ctu_stat.triggers = 0U;
    ctu_stat.results = 0U;
    ctu_stat.wrong = 0U;
    ctu_stat.errors = 0U;
    phase = STARTING;
    irq_enable(700U, 4U);
    irq_enable(709U, 4U);
    CTU_0.IR.R = IR_MRS_IE;
}

void ctu_stop(void)
{
    phase = IDLE;
    CTU_0.IR.R = 0U;
    CTU_0.FCR.R = 0U;
    CTU_0.TGSISR.R = 0U;
    CTU_0.CR.R = 0x0001U;
}

void ctu_mrs_isr(void)
{
    CTU_0.IFR.R = 1U;
    if (phase == STARTING) {
        phase = COUNTING;
    }
    if (phase != COUNTING) {
        return;
    }
    ctu_stat.triggers++;
    ctu_stat.errors |= CTU_0.EFR.R & EFR_BAD;
}

void ctu_fifo_isr(void)
{
    while ((CTU_0.FST.R & FST_EMP0) == 0U) {
        uint32_t v = CTU_0.FR[0].R;

        if (phase != COUNTING) {
            continue;
        }
        ctu_stat.last = (uint16_t)(v & 0xFFFU);
        ctu_stat.results++;
        if (((v >> 16) & 0x1FU) != ADC_CH_FIRST && ((v >> 16) & 0xFU) != ADC_CH_FIRST) {
            ctu_stat.wrong++;
        }
    }
}
