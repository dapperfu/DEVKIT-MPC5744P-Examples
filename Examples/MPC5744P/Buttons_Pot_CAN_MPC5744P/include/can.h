/*
 * can.h - FlexCAN_0 on the DEVKIT-MPC5744P transceiver (PB0 TX, PB1 RX),
 * 500 kbit/s, standard identifiers, transmit only.
 */
#ifndef CAN_H_
#define CAN_H_

#include <stdint.h>

void can_init(void);

/* Send a data frame with up to 8 bytes. Does not wait: if the previous frame
 * is still waiting to be sent (no other node on the bus acknowledges it),
 * it is replaced by this one. Returns 0, or -1 when a frame was replaced. */
int can_send(uint32_t id, const uint8_t *data, uint8_t dlc);

/* Number of frames replaced before they were sent */
extern volatile uint32_t can_tx_dropped;

#endif /* CAN_H_ */
