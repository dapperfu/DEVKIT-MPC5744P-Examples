/*
 * etimer.c - eTimer_0 channels 0 to 5: capture and edge counting.
 *
 * A measurement is one sequence of four edges. Circuit 1 captures rising
 * and circuit 2 falling edges, in turn, circuit 1 first after ARM
 * (MPC5744PRM 39.3.15), so the FIFOs hold rise, fall, rise, fall. The
 * interrupt reads them and disarms; etimer_read() arms again. At most one
 * interrupt per channel and read, whatever the input frequency.
 * Implements: HIL-SRS-003, HIL-SRS-004
 */
#include "MPC5744P.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"
#include "etimer.h"

#define CTRL1_COUNT      (1U << 13)
#define CTRL1_EDGE       (2U << 13)
#define CTRL1_PRISRC(s)  ((uint32_t)(s) << 8)
#define SRC_MOTC(p)      (0x18U + (p))
/* COMP1 up, COMP2 down; CAPT2 falling, CAPT1 rising; two words */
#define CCCTRL_CAPTURE   0x0264U
#define CCCTRL_ARM       0x0001U
#define STS_ICF          0x00C0U
#define INT_ICF2IE       0x0080U
#define CTRL3_C2FCNT(v)  (((uint32_t)(v) >> 5) & 7U)
#define CTRL3_C1FCNT(v)  (((uint32_t)(v) >> 2) & 7U)

static const uint8_t etc_pad[ETIMER_CHS] =
    { PAD_ETC0, PAD_ETC1, PAD_ETC2, PAD_ETC3, PAD_ETC4, PAD_ETC5 };
static const uint8_t etc_imcr[ETIMER_CHS] =
    { IMCR_ETC0, IMCR_ETC1, IMCR_ETC2, IMCR_ETC3, IMCR_ETC4, IMCR_ETC5 };
static const uint8_t etc_sss[ETIMER_CHS] =
    { SSS_ETC0, SSS_ETC1, SSS_ETC2, SSS_ETC3, SSS_ETC4, SSS_ETC5 };

etimer_stat_t etimer_stat[ETIMER_CHS];

static struct {
    volatile uint16_t edge[3];      /* rise, fall, rise */
    volatile uint8_t ready;
    volatile uint8_t prsc;
} sample[ETIMER_CHS];

static void drain(uint32_t ch)
{
    uint32_t n;

    for (n = 0U; (n < 4U) && (CTRL3_C1FCNT(ETIMER_0.CH[ch].CTRL3.R) != 0U); n++) {
        (void)ETIMER_0.CH[ch].CAPT1.R;
    }
    for (n = 0U; (n < 4U) && (CTRL3_C2FCNT(ETIMER_0.CH[ch].CTRL3.R) != 0U); n++) {
        (void)ETIMER_0.CH[ch].CAPT2.R;
    }
}

static void arm(uint32_t ch)
{
    sample[ch].ready = 0U;
    ETIMER_0.CH[ch].STS.R = STS_ICF;        /* w1c */
    ETIMER_0.CH[ch].INTDMA.R = INT_ICF2IE;
    ETIMER_0.CH[ch].CCCTRL.R = CCCTRL_CAPTURE | CCCTRL_ARM;
}

static void take(uint32_t ch)
{
    uint16_t now = ETIMER_0.CH[ch].CNTR.R;
    uint16_t last;

    if (CTRL3_C2FCNT(ETIMER_0.CH[ch].CTRL3.R) < 2U) {
        /* The manual gives two meanings of CFWM. Should the flag come with
         * the first word, stop its interrupt: etimer_read() polls. */
        ETIMER_0.CH[ch].INTDMA.R = 0U;
        return;
    }
    ETIMER_0.CH[ch].INTDMA.R = 0U;
    ETIMER_0.CH[ch].CCCTRL.R = CCCTRL_CAPTURE;      /* disarm */
    sample[ch].edge[0] = ETIMER_0.CH[ch].CAPT1.R;
    sample[ch].edge[1] = ETIMER_0.CH[ch].CAPT2.R;
    sample[ch].edge[2] = ETIMER_0.CH[ch].CAPT1.R;
    last = ETIMER_0.CH[ch].CAPT2.R;
    drain(ch);
    ETIMER_0.CH[ch].STS.R = STS_ICF;
    etimer_stat[ch].latency_ns =
        (((uint32_t)(uint16_t)(now - last) << sample[ch].prsc) * 25U) / 4U;
    sample[ch].ready = 1U;
}

void etimer_range(uint32_t ch, uint8_t prsc)
{
    ETIMER_0.ENBL.R &= (uint16_t)~(1U << ch);
    ETIMER_0.CH[ch].INTDMA.R = 0U;
    ETIMER_0.CH[ch].CCCTRL.R = CCCTRL_CAPTURE;
    drain(ch);
    sample[ch].prsc = prsc;
    ETIMER_0.CH[ch].CTRL2.R = 0U;
    ETIMER_0.CH[ch].COMP1.R = 0xFFFFU;
    ETIMER_0.CH[ch].CNTR.R = 0U;
    ETIMER_0.CH[ch].CTRL1.R =
        (uint16_t)(CTRL1_COUNT | CTRL1_PRISRC(SRC_MOTC(prsc)) | ch);
    ETIMER_0.ENBL.R |= (uint16_t)(1U << ch);
    arm(ch);
}

void etimer_pulls(uint32_t on)
{
    uint32_t ch;

    for (ch = 0U; ch < ETIMER_CHS; ch += 2U) {
        pad_input(etc_pad[ch], (on != 0U) ? 1U : 0U);
    }
}

void etimer_init(void)
{
    uint32_t ch;

    ETIMER_0.ENBL.R = 0U;
    for (ch = 0U; ch < ETIMER_CHS; ch++) {
        pad_input(etc_pad[ch], 1U);
        pad_route(etc_imcr[ch], etc_sss[ch]);
        ETIMER_0.CH[ch].CTRL3.R = 0U;
        etimer_range(ch, 7U);
        irq_enable(611U + ch, 5U);
    }
}

void etimer_filter(uint8_t period, uint8_t count)
{
    uint32_t ch;

    for (ch = 0U; ch < ETIMER_CHS; ch++) {
        ETIMER_0.CH[ch].FILT.R =
            (uint16_t)((((uint32_t)count & 7U) << 8) | period);
    }
}

int etimer_read(uint32_t ch, capture_t *out)
{
    int ok;

    if ((sample[ch].ready == 0U) && (ETIMER_0.CH[ch].INTDMA.R == 0U) &&
        (CTRL3_C2FCNT(ETIMER_0.CH[ch].CTRL3.R) >= 2U)) {
        take(ch);
    }
    if (sample[ch].ready == 0U) {
        return 0;
    }
    ok = capture_eval(HZ_MOTC, sample[ch].prsc, sample[ch].edge[0],
                      sample[ch].edge[1], sample[ch].edge[2], out);
    if (ok == 0) {
        etimer_stat[ch].captures++;
    } else {
        etimer_stat[ch].overruns++;
    }
    arm(ch);
    return (ok == 0) ? 1 : 0;
}

void etimer_count_start(void)
{
    uint32_t ch;

    ETIMER_0.ENBL.R = 0U;
    for (ch = 0U; ch < ETIMER_CHS; ch++) {
        ETIMER_0.CH[ch].INTDMA.R = 0U;
        ETIMER_0.CH[ch].CCCTRL.R = 0U;
        ETIMER_0.CH[ch].CTRL1.R = (uint16_t)(CTRL1_EDGE | CTRL1_PRISRC(ch));
        ETIMER_0.CH[ch].CNTR.R = 0U;
    }
    ETIMER_0.ENBL.R = 0x3FU;
}

void etimer_count_stop(uint16_t edges[ETIMER_CHS])
{
    uint32_t ch;

    ETIMER_0.ENBL.R = 0U;
    for (ch = 0U; ch < ETIMER_CHS; ch++) {
        edges[ch] = ETIMER_0.CH[ch].CNTR.R;
    }
}

uint32_t etimer_pin(uint32_t ch)
{
    return pad_read(etc_pad[ch]);
}

void etimer_isr0(void) { take(0U); }
void etimer_isr1(void) { take(1U); }
void etimer_isr2(void) { take(2U); }
void etimer_isr3(void) { take(3U); }
void etimer_isr4(void) { take(4U); }
void etimer_isr5(void) { take(5U); }
