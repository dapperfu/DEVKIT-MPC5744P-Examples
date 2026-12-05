/*
 * can.c - FlexCAN_0 on the DEVKIT-MPC5744P transceiver (PB0 TX, PB1 RX),
 * 500 kbit/s, standard identifiers, for use from FreeRTOS tasks.
 *
 * Bit timing and pins as in the FlexCAN_MPC5744P example (initCAN_0).
 */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "MPC5744P.h"
#include "project.h"
#include "board.h"
#include "can.h"

/* Message buffer CODE values */
#define MB_RX_EMPTY        0x4U
#define MB_TX_INACTIVE     0x8U
#define MB_TX_DATA         0xCU
#define MB_CODE(cs)        (((cs) >> 24) & 0xFU)
#define MB_DLC(cs)         (((cs) >> 16) & 0xFU)
#define MB_CS(code, dlc)   (((uint32_t)(code) << 24) | ((uint32_t)(dlc) << 16))
#define MB_ID_STD(id)      (((uint32_t)(id) & 0x7FFU) << 18)

#define CAN_RX_QUEUE_LEN   8U
#define CAN_TX_WAIT_TICKS  5U
#define CAN_RX_VECTOR      523     /* FLEXCAN_BUF_04_07, FlexCAN_0 */
#define CAN_RX_PRIORITY    3U

volatile uint32_t can_tx_dropped;
volatile uint32_t can_rx_lost;

static QueueHandle_t rx_queue;

int can_init(uint32_t rx_id)
{
    uint8_t i;

    rx_queue = xQueueCreate(CAN_RX_QUEUE_LEN, sizeof(can_frame_t));
    if (rx_queue == NULL) {
        return -1;
    }

    CAN_0.MCR.B.MDIS = 1;              /* off to select the clock source */
    CAN_0.CTRL1.B.CLKSRC = 0;          /* oscillator clock, 40 MHz */
    CAN_0.MCR.B.MDIS = 0;              /* on, in freeze mode */
    while (!CAN_0.MCR.B.FRZACK) {}
    CAN_0.CTRL1.R = 0x04DB0086;        /* 500 kbit/s, 16 time quanta per bit */

    for (i = 0; i < 64; i++) {
        CAN_0.MB[i].CS.R = 0;          /* all message buffers inactive */
    }
    CAN_0.MB[CAN_MB_IO].CS.R = MB_CS(MB_TX_INACTIVE, 0);
    CAN_0.MB[CAN_MB_STATUS].CS.R = MB_CS(MB_TX_INACTIVE, 0);
    for (i = 0; i < CAN_MB_XCP_TX_COUNT; i++) {
        CAN_0.MB[CAN_MB_XCP_TX + i].CS.R = MB_CS(MB_TX_INACTIVE, 0);
    }

    CAN_0.MB[CAN_MB_XCP_RX].ID.R = MB_ID_STD(rx_id);
    CAN_0.MB[CAN_MB_XCP_RX].CS.R = MB_CS(MB_RX_EMPTY, 0);
    CAN_0.RXMGMASK.R = 0x1FFFFFFF;     /* every identifier bit must match */

    SIUL2.MSCR[PB0].B.SSS = 1;         /* PB0: CAN0_TX */
    SIUL2.MSCR[PB0].B.OBE = 1;
    SIUL2.MSCR[PB0].B.SRC = 3;
    SIUL2.MSCR[PB1].B.IBE = 1;         /* PB1: CAN0_RX */
    SIUL2.IMCR[32].B.SSS = 2;

    CAN_0.IMASK1.R = 1UL << CAN_MB_XCP_RX;
    INTC_0.PSR[CAN_RX_VECTOR].R = (uint16_t)(0x8000U | CAN_RX_PRIORITY);

    CAN_0.MCR.R = 0x0000003F;          /* leave freeze mode, 64 buffers */
    while (CAN_0.MCR.B.FRZACK & CAN_0.MCR.B.NOTRDY) {}

    return 0;
}

int can_send_any(uint8_t first_mb, uint8_t count, uint32_t id,
                 const uint8_t *data, uint8_t dlc)
{
    uint32_t waited = 0;
    uint8_t mb = first_mb;
    uint8_t i;
    int ret = 0;

    if (dlc > 8U) {
        dlc = 8U;
    }

    for (;;) {
        for (i = 0; i < count; i++) {
            if (MB_CODE(CAN_0.MB[first_mb + i].CS.R) != MB_TX_DATA) {
                break;
            }
        }
        if (i < count) {
            mb = (uint8_t)(first_mb + i);  /* a buffer with no frame waiting */
            break;
        }
        if (waited >= CAN_TX_WAIT_TICKS) {
            CAN_0.MB[mb].CS.R = MB_CS(MB_TX_INACTIVE, 0); /* give it up */
            can_tx_dropped++;
            ret = -1;
            break;
        }
        vTaskDelay(1);
        waited++;
    }

    CAN_0.IFLAG1.R = 1UL << mb;        /* clear the buffer's flag (w1c) */
    CAN_0.MB[mb].ID.R = MB_ID_STD(id);
    for (i = 0; i < dlc; i++) {
        CAN_0.MB[mb].DATA.B[i] = data[i];
    }
    CAN_0.MB[mb].CS.R = MB_CS(MB_TX_DATA, dlc); /* send */

    return ret;
}

int can_send(uint8_t mb, uint32_t id, const uint8_t *data, uint8_t dlc)
{
    return can_send_any(mb, 1, id, data, dlc);
}

int can_receive(can_frame_t *frame, uint32_t timeout_ticks)
{
    return (xQueueReceive(rx_queue, frame, (TickType_t)timeout_ticks) == pdPASS) ? 0 : -1;
}

/* INTC vector 523: FlexCAN_0 message buffers 4..7 */
void CAN0_MB4_7_ISR(void)
{
    BaseType_t woken = pdFALSE;
    can_frame_t frame;
    uint32_t cs;
    uint8_t i;

    if (CAN_0.IFLAG1.R & (1UL << CAN_MB_XCP_RX)) {
        cs = CAN_0.MB[CAN_MB_XCP_RX].CS.R;     /* reading CS locks the buffer */
        frame.dlc = (uint8_t)MB_DLC(cs);
        if (frame.dlc > 8U) {
            frame.dlc = 8U;
        }
        for (i = 0; i < 8U; i++) {
            frame.data[i] = (i < frame.dlc) ? CAN_0.MB[CAN_MB_XCP_RX].DATA.B[i] : 0U;
        }
        (void)CAN_0.TIMER.R;                   /* reading TIMER unlocks it */
        CAN_0.IFLAG1.R = 1UL << CAN_MB_XCP_RX; /* clear the flag (w1c) */

        if (xQueueSendFromISR(rx_queue, &frame, &woken) != pdPASS) {
            can_rx_lost++;
        }
    }

    portYIELD_FROM_ISR(woken);
}
