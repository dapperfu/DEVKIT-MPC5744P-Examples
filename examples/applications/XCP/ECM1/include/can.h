/*
 * can.h - FlexCAN_0 on the DEVKIT-MPC5744P transceiver (PB0 TX, PB1 RX),
 * 500 kbit/s, standard identifiers, for use from FreeRTOS tasks.
 */
#ifndef CAN_H_
#define CAN_H_

#include <stdint.h>

typedef struct {
    uint8_t dlc;
    uint8_t data[8];
} can_frame_t;

/* Call before the scheduler starts. Frames with identifier rx_id are
 * received by interrupt into a queue. Returns 0 on success. */
int can_init(uint32_t rx_id);

/* Send a data frame from message buffer mb. Waits a few ticks for the
 * previous frame of that buffer to leave; if it does not (no other node on
 * the bus), that frame is dropped. Returns 0, or -1 when a frame was dropped.
 * Task context only, one task per message buffer. */
int can_send(uint8_t mb, uint32_t id, const uint8_t *data, uint8_t dlc);

/* As can_send(), from the first of the buffers first_mb .. first_mb + count - 1
 * that has no frame waiting, so that up to count frames can be queued
 * without waiting. One task at a time per group of buffers. */
int can_send_any(uint8_t first_mb, uint8_t count, uint32_t id,
                 const uint8_t *data, uint8_t dlc);

/* Wait for a received frame. Returns 0, or -1 on timeout. */
int can_receive(can_frame_t *frame, uint32_t timeout_ticks);

/* Number of frames given up by can_send() and lost by the receive queue */
extern volatile uint32_t can_tx_dropped;
extern volatile uint32_t can_rx_lost;

#endif /* CAN_H_ */
