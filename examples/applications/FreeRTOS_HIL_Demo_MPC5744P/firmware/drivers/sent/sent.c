/*
 * sent.c - three synthesized SENT outputs and the SRX receivers.
 *
 * PIT_0 channel 1 interrupts once per tick and moves three edges: the jitter
 * is the interrupt latency, so the tick is a slow one.
 * Implements: HIL-SRS-015
 */
#include "MPC5744P.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"
#include "sent.h"

#define PAUSE_TICKS      100U
#define GBL_FAST_CLR     0x00000010UL
#define GBL_SENT_EN      0x00000001UL
#define GBL_TSPRSC       (79UL << 24)
#define CONFIG_CRC       0x00000104UL
#define DATA_SIX         0x66000000UL
#define ST_CRC           0x00020000UL
#define ST_OTHER         0x0D3D0000UL   /* without the slow message */

sent_stat_t sent_stat[SENT_CHS];

static const uint8_t out_pad[SENT_CHS] =
    { PAD_SENT_OUT0, PAD_SENT_OUT1, PAD_SENT_OUT2 };

static struct {
    uint16_t pulse[SENT_PULSES];
    uint16_t at;                        /* tick in the pulse */
    uint8_t n;                          /* pulse in the frame */
} tx[SENT_CHS];

static void srx_start(volatile struct SRX_tag *srx, uint32_t chans,
                      uint32_t tick_us)
{
    uint32_t c;

    srx->GBL_CTRL.R = 0U;
    srx->CHNL_EN.R = 0U;
    for (c = 0U; c < 2U; c++) {
        srx->CH[c].CLK_CTRL.R = tick_us * (HZ_SENT / 1000000UL);
        srx->CH[c].CONFIG.R = CONFIG_CRC;
        srx->CH[c].STATUS.R = 0xFFFFFFFFUL;
    }
    srx->DATA_CTRL1.R = DATA_SIX;
    srx->GBL_CTRL.R = GBL_TSPRSC | GBL_FAST_CLR | GBL_SENT_EN;
    srx->CHNL_EN.R = chans;
}

void sent_start(uint32_t tick_us, const uint32_t data[SENT_CHS], int bad_crc)
{
    uint32_t i;

    sent_stop();
    for (i = 0U; i < SENT_CHS; i++) {
        pad_output(out_pad[i], 1U);
        sent_encode(0U, data[i], bad_crc, PAUSE_TICKS, tx[i].pulse);
        tx[i].at = 0U;
        tx[i].n = SENT_PULSES - 1U;     /* idle first */
        sent_stat[i].sent = 0U;
        sent_stat[i].valid = 0U;
        sent_stat[i].crc_errors = 0U;
        sent_stat[i].other_errors = 0U;
    }
    pad_input(PAD_SENT_IN0, 2U);
    pad_route(IMCR_SENT_IN0, SSS_SENT_IN0);
    pad_input(PAD_SENT_IN1, 2U);
    pad_route(IMCR_SENT_IN1, SSS_SENT_IN1);
    pad_input(PAD_SENT_IN2, 2U);
    pad_route(IMCR_SENT_IN2, SSS_SENT_IN2);
    srx_start(&SRX_0, 3U, tick_us);
    srx_start(&SRX_1, 1U, tick_us);
    irq_enable(226U + PIT_CH_SENT, 7U); /* above all others: least jitter */
    pit_start(PIT_CH_SENT, tick_us * STM_PER_US);
}

void sent_stop(void)
{
    uint32_t i;

    pit_stop(PIT_CH_SENT);
    SRX_0.GBL_CTRL.R = 0U;
    SRX_1.GBL_CTRL.R = 0U;
    for (i = 0U; i < SENT_CHS; i++) {
        pad_write(out_pad[i], 0U);
    }
}

static void poll_one(volatile struct SRX_tag *srx, uint32_t c, sent_stat_t *s)
{
    uint32_t st = srx->CH[c].STATUS.R & (ST_CRC | ST_OTHER);

    srx->CH[c].STATUS.R = st;           /* w1c */
    if ((st & ST_CRC) != 0U) {
        s->crc_errors++;
    }
    if ((st & ST_OTHER) != 0U) {
        s->other_errors++;
    }
    if ((srx->FMSG_RDY.R & (1UL << c)) != 0U) {
        uint32_t d = srx->CHANNEL[c].FMSG_DATA.R;

        (void)srx->CHANNEL[c].FMSG_CRC.R;
        (void)srx->CHANNEL[c].FMSG_TS.R;
        srx->FMSG_RDY.R = 1UL << c;
        if ((st & ST_CRC) == 0U) {
            s->valid++;
            s->data = d & 0x00FFFFFFUL;
        }
    }
}

void sent_poll(void)
{
    poll_one(&SRX_0, 0U, &sent_stat[0]);
    poll_one(&SRX_0, 1U, &sent_stat[1]);
    poll_one(&SRX_1, 0U, &sent_stat[2]);
}

void sent_pit_isr(void)
{
    uint32_t i;

    pit_ack(PIT_CH_SENT);
    for (i = 0U; i < SENT_CHS; i++) {
        tx[i].at++;
        if (tx[i].at >= tx[i].pulse[tx[i].n]) {
            tx[i].at = 0U;
            tx[i].n++;
            if (tx[i].n >= SENT_PULSES) {
                tx[i].n = 0U;
                sent_stat[i].sent++;
            }
            pad_write(out_pad[i], 0U);
        } else if (tx[i].at == SENT_LOW_TICKS) {
            pad_write(out_pad[i], 1U);
        }
    }
}
