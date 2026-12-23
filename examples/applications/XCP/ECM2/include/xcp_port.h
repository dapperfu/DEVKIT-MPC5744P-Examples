/*
 * xcp_port.h - the XCP server (xcp/) on FlexCAN_0 under FreeRTOS.
 */
#ifndef XCP_PORT_H_
#define XCP_PORT_H_

#include "xcp.h"

/* Create the lock, start the server on CAN and create the task that feeds
 * it the received commands. Call after can_init(), before the scheduler
 * starts. Returns 0 on success. */
int xcp_port_start(unsigned priority);

#endif /* XCP_PORT_H_ */
