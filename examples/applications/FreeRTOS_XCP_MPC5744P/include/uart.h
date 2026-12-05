/*
 * uart.h - LINFlexD_1 as UART (the OpenSDA virtual serial port of the
 * DEVKIT-MPC5744P), 19200 baud 8N1, polled transmit.
 */
#ifndef UART_H_
#define UART_H_

#include <stdint.h>

void uart_init(void);
void uart_write(const char *buf, uint32_t len);
void uart_puts(const char *str);

#endif /* UART_H_ */
