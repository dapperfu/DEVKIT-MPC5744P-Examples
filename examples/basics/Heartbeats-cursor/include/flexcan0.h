/*
 * flexcan0.h - FlexCAN_0 transmit mailboxes for Heartbeats.
 *
 * Implements: HB-CAN-001, HB-TX-001
 */
#ifndef FLEXCAN0_H
#define FLEXCAN0_H

#include "heartbeats.h"

void flexcan0_init(void);
int flexcan0_submit(const heartbeat_frame_t *frame);

#endif /* FLEXCAN0_H */
