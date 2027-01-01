/* flexcan.h - FlexCAN_0 and FlexCAN_1, normal mode, for FreeRTOS tasks */
#ifndef FLEXCAN_H
#define FLEXCAN_H

#include <stdint.h>

#define CAN_BUSES   2U

typedef struct {
    uint32_t id;
    uint8_t bus;
    uint8_t dlc;
    uint8_t data[8];
} can_frame_t;

/* Transmit rings: each keeps its order. The bus takes the lower identifier
 * of the two frames that head them. */
typedef enum { CAN_TX_GENERAL = 0, CAN_TX_XCP = 1, CAN_TX_RINGS = 2 } can_ring_t;

typedef struct {
    volatile uint32_t tx;
    volatile uint32_t rx;
    volatile uint32_t dropped;      /* ring full: nobody acknowledges */
    volatile uint32_t lost;         /* received, no room in the queue */
    volatile uint32_t bus_off;
    volatile uint32_t errors;       /* bus error interrupts */
} can_stat_t;

extern can_stat_t can_stat[CAN_BUSES];

int can_init(void);                 /* queue; 0, or -1 without memory */
int can_rate_ok(uint32_t kbps);     /* 125, 250, 500 */
/* Start, or restart with another bit rate. rx_ids: up to four, 0 ends. */
int can_start(uint32_t bus, uint32_t kbps, const uint16_t rx_ids[4]);
/* 0, or -1 when the ring is full. Never waits. Tasks only. */
int can_send(uint32_t bus, can_ring_t ring, uint32_t id, const uint8_t *data,
             uint8_t dlc);
int can_receive(can_frame_t *frame, uint32_t ticks);

void can0_tx_isr(void);             /* vector 524, MB 8 to 11 */
void can1_tx_isr(void);             /* vector 537 */
void can0_rx_isr(void);             /* vector 523, MB 4 to 7 */
void can1_rx_isr(void);             /* vector 536 */
void can0_error_isr(void);          /* vectors 520, 521 */
void can1_error_isr(void);          /* vectors 533, 534 */

#endif
