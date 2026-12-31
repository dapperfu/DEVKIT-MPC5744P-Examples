/*
 * can.c - FlexCAN_0 on the DEVKIT-MPC5744P transceiver (PB0 TX, PB1 RX),
 * 500 kbit/s, standard identifiers, polled (no interrupts).
 *
 * Bit timing and pins as in the FlexCAN_MPC5744P example (initCAN_0), but
 * on the bus instead of in loopback mode.
 */
#include "MPC5744P.h"
#include "project.h"
#include "board.h"
#include "can.h"
#include "led.h"

/* Message buffer CODE values */
#define MB_RX_EMPTY        0x4U
#define MB_TX_INACTIVE     0x8U
#define MB_TX_DATA         0xCU
#define MB_CODE(cs)        (((cs) >> 24) & 0xFU)
#define MB_DLC(cs)         (((cs) >> 16) & 0xFU)
#define MB_CS(code, dlc)   (((uint32_t)(code) << 24) | ((uint32_t)(dlc) << 16))
#define MB_ID_STD(id)      (((uint32_t)(id) & 0x7FFU) << 18)

volatile uint32_t can_tx_dropped;

void can_init(uint32_t rx_id)
{
    uint8_t i;

    CAN_0.MCR.B.MDIS = 1;              /* off to select the clock source */
    CAN_0.CTRL1.B.CLKSRC = 0;          /* oscillator clock, 40 MHz */
    CAN_0.MCR.B.MDIS = 0;              /* on, in freeze mode */
    while (!CAN_0.MCR.B.FRZACK) {}
    CAN_0.CTRL1.R = 0x04DB0086;        /* 500 kbit/s, 16 time quanta per bit */

    for (i = 0; i < 64; i++) {
        CAN_0.MB[i].CS.R = 0;          /* all message buffers inactive */
    }
    CAN_0.MB[CAN_MB_DEVKIT_IO].CS.R = MB_CS(MB_TX_INACTIVE, 0);
    CAN_0.MB[CAN_MB_XCP_TX].CS.R = MB_CS(MB_TX_INACTIVE, 0);

    CAN_0.MB[CAN_MB_XCP_RX].ID.R = MB_ID_STD(rx_id);
    CAN_0.MB[CAN_MB_XCP_RX].CS.R = MB_CS(MB_RX_EMPTY, 0);
    CAN_0.RXMGMASK.R = 0x1FFFFFFF;     /* every identifier bit must match */

    SIUL2.MSCR[PB0].B.SSS = 1;         /* PB0: CAN0_TX */
    SIUL2.MSCR[PB0].B.OBE = 1;
    SIUL2.MSCR[PB0].B.SRC = 3;
    SIUL2.MSCR[PB1].B.IBE = 1;         /* PB1: CAN0_RX */
    SIUL2.IMCR[32].B.SSS = 2;

    CAN_0.MCR.R = 0x0000003F;          /* leave freeze mode, 64 buffers */
    while (CAN_0.MCR.B.FRZACK & CAN_0.MCR.B.NOTRDY) {}
}

int can_send(uint8_t mb, uint32_t id, const uint8_t *data, uint8_t dlc,
             uint32_t wait_ticks)
{
    uint32_t start = led_ticks();
    uint8_t i;
    int ret = 0;

    if (dlc > 8U) {
        dlc = 8U;
    }

    while (MB_CODE(CAN_0.MB[mb].CS.R) == MB_TX_DATA) {
        if ((led_ticks() - start) >= wait_ticks) {
            CAN_0.MB[mb].CS.R = MB_CS(MB_TX_INACTIVE, 0); /* give it up */
            can_tx_dropped++;
            ret = -1;
            break;
        }
    }

    CAN_0.IFLAG1.R = 1UL << mb;        /* clear the buffer's flag (w1c) */
    CAN_0.MB[mb].ID.R = MB_ID_STD(id);
    for (i = 0; i < dlc; i++) {
        CAN_0.MB[mb].DATA.B[i] = data[i];
    }
    CAN_0.MB[mb].CS.R = MB_CS(MB_TX_DATA, dlc); /* send */

    return ret;
}

void can_flush(uint8_t mb, uint32_t wait_ticks)
{
    uint32_t start = led_ticks();

    while ((MB_CODE(CAN_0.MB[mb].CS.R) == MB_TX_DATA) &&
           ((led_ticks() - start) < wait_ticks)) {}
}

int can_receive(can_frame_t *frame)
{
    uint32_t cs;
    uint8_t i;

    if ((CAN_0.IFLAG1.R & (1UL << CAN_MB_XCP_RX)) == 0U) {
        return -1;
    }

    cs = CAN_0.MB[CAN_MB_XCP_RX].CS.R;     /* reading CS locks the buffer */
    frame->dlc = (uint8_t)MB_DLC(cs);
    if (frame->dlc > 8U) {
        frame->dlc = 8U;
    }
    for (i = 0; i < 8U; i++) {
        frame->data[i] = (i < frame->dlc) ? CAN_0.MB[CAN_MB_XCP_RX].DATA.B[i] : 0U;
    }
    (void)CAN_0.TIMER.R;                   /* reading TIMER unlocks it */
    CAN_0.IFLAG1.R = 1UL << CAN_MB_XCP_RX; /* clear the flag (w1c) */

    return 0;
}
