/*
 * flexcan.c - FlexCAN_0 and FlexCAN_1 in normal mode. Bit timing and start
 * sequence as in FreeRTOS_XCP_MPC5744P/src/can.c.
 *
 * Sending never waits: a frame goes to a ring, and the transmit interrupt
 * moves it on to the message buffer of that ring.
 * Implements: HIL-SRS-012, HIL-SRS-013
 */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "MPC5744P.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"
#include "flexcan.h"

#define MB_RX_FIRST     4U
#define MB_TX_FIRST     8U
#define CS(code, dlc)   (((uint32_t)(code) << 24) | ((uint32_t)(dlc) << 16))
#define RX_EMPTY        0x4U
#define TX_INACTIVE     0x8U
#define TX_DATA         0xCU
#define CTRL1_16TQ      0x00DB0086UL    /* 16 quanta, sampled at 75 % */
#define CTRL1_INTS      0x0000C000UL    /* BOFFMSK, ERRMSK */
#define ESR1_BOFFINT    0x00000004UL
#define ESR1_ERRINT     0x00000002UL
#define RX_QUEUE        32U
#define RING            32U             /* a power of two */

can_stat_t can_stat[CAN_BUSES];

static volatile struct CAN_tag *const regs[CAN_BUSES] = { &CAN_0, &CAN_1 };
static const uint16_t vector_tx[CAN_BUSES] = { 524U, 537U };

static struct {
    can_frame_t slot[RING];
    volatile uint32_t head;             /* written by tasks */
    volatile uint32_t tail;             /* frame in the message buffer */
    volatile uint32_t busy;
} ring[CAN_BUSES][CAN_TX_RINGS];

static QueueHandle_t rx_queue;

int can_init(void)
{
    static StaticQueue_t queue;
    static uint8_t store[RX_QUEUE * sizeof(can_frame_t)];

    rx_queue = xQueueCreateStatic(RX_QUEUE, sizeof(can_frame_t), store, &queue);
    pad_periph_out(PAD_CAN0_TX, 1U);
    pad_input(PAD_CAN0_RX, 2U);
    pad_route(IMCR_CAN0_RX, SSS_CAN0_RX);
    pad_periph_out(PAD_CAN1_TX, 1U);
    pad_input(PAD_CAN1_RX, 2U);         /* recessive with no transceiver */
    pad_route(IMCR_CAN1_RX, SSS_CAN1_RX);
    return 0;
}

int can_rate_ok(uint32_t kbps)
{
    return ((kbps == 125U) || (kbps == 250U) || (kbps == 500U)) ? 1 : 0;
}

int can_start(uint32_t bus, uint32_t kbps, const uint16_t rx_ids[4])
{
    volatile struct CAN_tag *can = regs[bus];
    uint32_t vec = vector_tx[bus];
    uint32_t i;
    uint32_t imask = 3UL << MB_TX_FIRST;

    if (can_rate_ok(kbps) == 0) {
        return -1;
    }
    taskENTER_CRITICAL();
    can->MCR.B.MDIS = 1U;
    while (can->MCR.B.LPMACK == 0U) {
    }
    can->CTRL1.B.CLKSRC = 0U;           /* the crystal */
    can->MCR.B.MDIS = 0U;
    can->MCR.B.FRZ = 1U;
    can->MCR.B.HALT = 1U;
    while (can->MCR.B.FRZACK == 0U) {
    }
    can->CTRL1.R = (((HZ_CAN_OSC / 16000UL) / kbps - 1U) << 24) | CTRL1_16TQ |
                   CTRL1_INTS;
    for (i = 0U; i < 64U; i++) {
        can->MB[i].CS.R = 0U;
    }
    can->RXMGMASK.R = 0x1FFFFFFFUL;     /* every identifier bit counts */
    for (i = 0U; (i < 4U) && (rx_ids[i] != 0U); i++) {
        can->MB[MB_RX_FIRST + i].ID.R = (uint32_t)rx_ids[i] << 18;
        can->MB[MB_RX_FIRST + i].CS.R = CS(RX_EMPTY, 0U);
        imask |= 1UL << (MB_RX_FIRST + i);
    }
    for (i = 0U; i < CAN_TX_RINGS; i++) {
        can->MB[MB_TX_FIRST + i].CS.R = CS(TX_INACTIVE, 0U);
        ring[bus][i].head = 0U;
        ring[bus][i].tail = 0U;
        ring[bus][i].busy = 0U;
    }
    can->IFLAG1.R = 0xFFFFFFFFUL;
    can->ESR1.R = ESR1_BOFFINT | ESR1_ERRINT;
    can->IMASK1.R = imask;
    irq_enable(vec - 4U, 3U);           /* error */
    irq_enable(vec - 3U, 3U);           /* bus off */
    irq_enable(vec - 1U, 4U);           /* receive */
    irq_enable(vec, 4U);
    can->MCR.R = 0x0000003FUL;          /* run, 64 message buffers */
    taskEXIT_CRITICAL();
    return 0;
}

/* Interrupts are off: in an interrupt, or in a critical section */
static void load(uint32_t bus, uint32_t r)
{
    volatile CAN_MB_tag *mb = &regs[bus]->MB[MB_TX_FIRST + r];
    const can_frame_t *f = &ring[bus][r].slot[ring[bus][r].tail % RING];
    uint32_t i;

    mb->ID.R = f->id << 18;
    for (i = 0U; i < 8U; i++) {
        mb->DATA.B[i] = f->data[i];
    }
    ring[bus][r].busy = 1U;
    mb->CS.R = CS(TX_DATA, f->dlc);
}

int can_send(uint32_t bus, can_ring_t r, uint32_t id, const uint8_t *data,
             uint8_t dlc)
{
    int ret = -1;

    taskENTER_CRITICAL();
    if ((ring[bus][r].head - ring[bus][r].tail) < RING) {
        can_frame_t *f = &ring[bus][r].slot[ring[bus][r].head % RING];

        memset(f->data, 0, sizeof f->data);
        f->id = id;
        f->dlc = (dlc > 8U) ? 8U : dlc;
        memcpy(f->data, data, f->dlc);
        ring[bus][r].head++;
        if (ring[bus][r].busy == 0U) {
            load(bus, (uint32_t)r);
        }
        ret = 0;
    } else {
        can_stat[bus].dropped++;
    }
    taskEXIT_CRITICAL();
    return ret;
}

int can_receive(can_frame_t *frame, uint32_t ticks)
{
    return (xQueueReceive(rx_queue, frame, (TickType_t)ticks) == pdPASS) ? 0 : -1;
}

static void tx_isr(uint32_t bus)
{
    uint32_t r;

    for (r = 0U; r < CAN_TX_RINGS; r++) {
        uint32_t flag = 1UL << (MB_TX_FIRST + r);

        if ((regs[bus]->IFLAG1.R & flag) != 0U) {
            regs[bus]->IFLAG1.R = flag;
            can_stat[bus].tx++;
            ring[bus][r].tail++;
            ring[bus][r].busy = 0U;
            if (ring[bus][r].head != ring[bus][r].tail) {
                load(bus, r);
            }
        }
    }
}

static void rx_isr(uint32_t bus)
{
    BaseType_t woken = pdFALSE;
    uint32_t m;

    for (m = MB_RX_FIRST; m < (MB_RX_FIRST + 4U); m++) {
        volatile CAN_MB_tag *mb = &regs[bus]->MB[m];
        uint32_t flag = 1UL << m;

        if ((regs[bus]->IFLAG1.R & regs[bus]->IMASK1.R & flag) != 0U) {
            can_frame_t f;
            uint32_t cs = mb->CS.R;         /* locks the buffer */
            uint32_t i;

            f.bus = (uint8_t)bus;
            f.id = (mb->ID.R >> 18) & 0x7FFU;
            f.dlc = (uint8_t)((cs >> 16) & 0xFU);
            if (f.dlc > 8U) {
                f.dlc = 8U;
            }
            for (i = 0U; i < 8U; i++) {
                f.data[i] = (i < f.dlc) ? mb->DATA.B[i] : 0U;
            }
            (void)regs[bus]->TIMER.R;       /* unlocks it */
            regs[bus]->IFLAG1.R = flag;
            can_stat[bus].rx++;
            if (((cs >> 24) & 0xFU) == 0x6U) {
                can_stat[bus].lost++;       /* OVERRUN: one before it */
            }
            if (xQueueSendFromISR(rx_queue, &f, &woken) != pdPASS) {
                can_stat[bus].lost++;
            }
        }
    }
    portYIELD_FROM_ISR(woken);
}

static void error_isr(uint32_t bus)
{
    uint32_t esr = regs[bus]->ESR1.R;

    regs[bus]->ESR1.R = esr & (ESR1_BOFFINT | ESR1_ERRINT);
    if ((esr & ESR1_BOFFINT) != 0U) {
        can_stat[bus].bus_off++;            /* recovers by itself */
    }
    if ((esr & ESR1_ERRINT) != 0U) {
        can_stat[bus].errors++;
    }
}

void can0_tx_isr(void) { tx_isr(0U); }
void can1_tx_isr(void) { tx_isr(1U); }
void can0_rx_isr(void) { rx_isr(0U); }
void can1_rx_isr(void) { rx_isr(1U); }
void can0_error_isr(void) { error_isr(0U); }
void can1_error_isr(void) { error_isr(1U); }
