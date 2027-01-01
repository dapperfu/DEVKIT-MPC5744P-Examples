/* xcp_port.h - the XCP server on FlexCAN_0 under FreeRTOS */
#ifndef XCP_PORT_H
#define XCP_PORT_H

#include <stdint.h>
#include "xcp.h"
#include "flexcan.h"

#define XCP_EVENTS 10U

extern const uint16_t xcp_event_ms[XCP_EVENTS];
extern volatile uint32_t xcp_refused;       /* DAQ starts over the budget */

int xcp_port_init(void);                    /* 0, or -1 without memory */
void xcp_port_rx(const can_frame_t *f);     /* a command, from a task */
void xcp_task(void *arg);

#endif
