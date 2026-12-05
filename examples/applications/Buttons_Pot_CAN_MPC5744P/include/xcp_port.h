/*
 * xcp_port.h - the XCP server (xcp/) on FlexCAN_0, polled from the main loop.
 */
#ifndef XCP_PORT_H_
#define XCP_PORT_H_

#include "xcp.h"

#define XCP_EVENT_10MS  "10ms"         /* the event channel of the main loop */

/* Start the server on CAN. Call after can_init() and led_init(). */
void xcp_port_init(void);

/* Give the server the command frame that arrived, if any. Call it often:
 * the main loop does while it waits for its next 10 ms tick. */
void xcp_port_poll(void);

#endif /* XCP_PORT_H_ */
