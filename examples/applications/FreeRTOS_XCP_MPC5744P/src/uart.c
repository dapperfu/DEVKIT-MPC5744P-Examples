/*
 * uart.c - LINFlexD_1 as UART (the OpenSDA virtual serial port of the
 * DEVKIT-MPC5744P), 19200 baud 8N1, polled transmit.
 *
 * Register values are those of the LINFlexD_UART_MPC5744P example.
 */
#include "MPC5744P.h"
#include "project.h"
#include "uart.h"

void uart_init(void)
{
    LINFlexD_1.LINCR1.R = 0x0081;      /* SLEEP=0, INIT=1 */
    while (0x1000 != (LINFlexD_1.LINSR.R & 0xF000)) {} /* wait for INIT mode */

    SIUL2.MSCR[PD9].B.SSS = 2;         /* PD9: LIN1_TXD */
    SIUL2.MSCR[PD9].B.OBE = 1;
    SIUL2.MSCR[PD9].B.SRC = 3;
    SIUL2.MSCR[PD12].B.IBE = 1;        /* PD12: LIN1_RXD */
    SIUL2.IMCR[166].B.SSS = 2;

    LINFlexD_1.UARTCR.R = 0x0001;      /* UART bit first, to unlock the others */
    LINFlexD_1.UARTCR.R = 0x0033;      /* 8 data bits, no parity, Tx and Rx on */

    /* LFDIV = HALFSYS_CLK / (16 * baud) = 80e6 / (16 * 19200) = 260.417 */
    LINFlexD_1.LINFBRR.R = 6;          /* 16 * 0.417 */
    LINFlexD_1.LINIBRR.R = 260;

    LINFlexD_1.LINCR1.R = 0x0080;      /* INIT=0: normal mode */
}

void uart_write(const char *buf, uint32_t len)
{
    uint32_t i;

    for (i = 0; i < len; i++) {
        LINFlexD_1.BDRL.B.DATA0 = (uint8_t)buf[i];
        while (1 != LINFlexD_1.UARTSR.B.DTFTFF) {} /* data transmitted */
        LINFlexD_1.UARTSR.R = 0x0002;  /* clear DTF only (w1c) */
    }
}

void uart_puts(const char *str)
{
    uint32_t len = 0;

    while (str[len] != '\0') {
        len++;
    }
    uart_write(str, len);
}
