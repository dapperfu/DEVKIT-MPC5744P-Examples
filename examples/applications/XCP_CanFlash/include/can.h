/*
 * can.h - FlexCAN_0 on the DEVKIT-MPC5744P transceiver (PB0 TX, PB1 RX),
 * 500 kbit/s, standard identifiers, polled (no interrupts).
 */
#ifndef CAN_H_
#define CAN_H_

#include <stdint.h>

typedef struct {
    uint8_t dlc;
    uint8_t data[8];
} can_frame_t;

/* Frames with identifier rx_id are received. Call after led_init():
 * can_send() waits with the 10 ms tick. */
void can_init(uint32_t rx_id);

/* Send a data frame with up to 8 bytes from message buffer mb. If the
 * previous frame of that buffer is still waiting to be sent (no other node
 * on the bus acknowledges it), wait up to wait_ticks 10 ms ticks for it,
 * then replace it by this one. wait_ticks 0 replaces it at once.
 * Returns 0, or -1 when a frame was replaced. */
int can_send(uint8_t mb, uint32_t id, const uint8_t *data, uint8_t dlc,
             uint32_t wait_ticks);

/* Wait up to wait_ticks 10 ms ticks until the frame in message buffer mb is
 * sent, for example before a reset. */
void can_flush(uint8_t mb, uint32_t wait_ticks);

/* Fetch the received frame, if there is one. Returns 0, or -1 when none
 * arrived. Does not wait. */
int can_receive(can_frame_t *frame);

/* Number of frames replaced before they were sent */
extern volatile uint32_t can_tx_dropped;

#endif /* CAN_H_ */
