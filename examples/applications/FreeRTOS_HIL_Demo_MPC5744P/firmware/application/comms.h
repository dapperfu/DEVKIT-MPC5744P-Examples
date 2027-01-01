/* comms.h - CAN messages and the UART to the host */
#ifndef COMMS_H
#define COMMS_H

#include <stdint.h>

int comms_init(void);               /* 0, or -1 without memory */
void comms_apply(void);             /* staged bit rates and UART settings */
int comms_uart_apply(uint32_t port);
void can_rx_task(void *arg);
void can_tx_task(void *arg);
void uart_task(void *arg);

#endif
