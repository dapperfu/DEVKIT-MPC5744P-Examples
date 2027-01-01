/* linflexd.h - LINFlexD_0 and LINFlexD_1 as interrupt-driven UARTs */
#ifndef LINFLEXD_H
#define LINFLEXD_H

#include <stdint.h>

#define UARTS       2U
#define UART_RING   256U        /* a power of two */

typedef enum { UART_NONE = 0, UART_EVEN = 1, UART_ODD = 2 } uart_parity_t;

typedef struct {
    volatile uint32_t tx;       /* bytes */
    volatile uint32_t rx;
    volatile uint32_t rx_irqs;
    volatile uint32_t tx_irqs;
    volatile uint32_t overflow; /* bytes lost: ring full, or BOF */
    volatile uint32_t framing;
    volatile uint32_t parity;
} uart_stat_t;

extern uart_stat_t uart_stat[UARTS];

int uart_config_ok(uint32_t baud, uint32_t parity, uint32_t stop_bits);
int uart_config(uint32_t port, uint32_t baud, uint32_t parity,
                uint32_t stop_bits);
/* Bytes taken; the rest did not fit in the ring */
uint32_t uart_write(uint32_t port, const uint8_t *buf, uint32_t len);
int uart_getc(uint32_t port);   /* -1 when nothing is there */
void uart_flush(uint32_t port);
/* This task is notified of every byte received on the port */
void uart_notify(uint32_t port, void *task);

void uart0_rx_isr(void);        /* vector 376 */
void uart0_tx_isr(void);        /* vector 377 */
void uart0_err_isr(void);       /* vector 378 */
void uart1_rx_isr(void);        /* vector 380 */
void uart1_tx_isr(void);        /* vector 381 */
void uart1_err_isr(void);       /* vector 382 */

#endif
