/*
 * uart.c - LINFlexD_1 as UART (the OpenSDA virtual serial port of the
 * DEVKIT-MPC5744P): 19200 baud, 8 data bits, no parity, polled transmit.
 *
 * Register values are those of the LINFlexD_UART_MPC5744P example.
 */
#include "board.h"
#include "hw_reg.h"

#define LINCR1_INIT_REQUEST   0x00000081UL  /* SLEEP = 0, INIT = 1 */
#define LINCR1_NORMAL         0x00000080UL  /* INIT = 0 */
#define LINSR_STATE_MASK      0x0000F000UL
#define LINSR_STATE_INIT      0x00001000UL
#define UARTCR_UART           0x00000001UL  /* UART mode; unlocks the other bits */
#define UARTCR_8N1_TX_RX      0x00000033UL  /* 8 data bits, no parity, Tx and Rx on */
#define UARTSR_DTF            0x00000002UL  /* data transmission completed */
#define MSCR_LIN1_TXD         0x32000002UL  /* fastest slew rate, output, function 2 */
#define MSCR_INPUT            0x00080000UL  /* input buffer on */
#define IMCR_LIN1_RXD_PD12    0x00000002UL

/* LFDIV = HALFSYS_CLK / (16 * baud) = 80 MHz / (16 * 19200) = 260.417 */
#define BAUD_INTEGER          260UL
#define BAUD_FRACTION         6UL           /* 16 * 0.417 */

void uart_init(void)
{
    reg32_write(LINFLEXD1_LINCR1, LINCR1_INIT_REQUEST);
    while ((reg32_read(LINFLEXD1_LINSR) & LINSR_STATE_MASK) != LINSR_STATE_INIT)
    {
        /* wait for initialization mode */
    }

    reg32_write(SIUL2_MSCR_PD9, MSCR_LIN1_TXD);
    reg32_write(SIUL2_MSCR_PD12, MSCR_INPUT);
    reg32_write(SIUL2_IMCR166, IMCR_LIN1_RXD_PD12);

    reg32_write(LINFLEXD1_UARTCR, UARTCR_UART);
    reg32_write(LINFLEXD1_UARTCR, UARTCR_8N1_TX_RX);
    reg32_write(LINFLEXD1_LINFBRR, BAUD_FRACTION);
    reg32_write(LINFLEXD1_LINIBRR, BAUD_INTEGER);

    reg32_write(LINFLEXD1_LINCR1, LINCR1_NORMAL);
}

void uart_putc(char c)
{
    reg32_write(LINFLEXD1_BDRL, (uint32_t)((uint8_t)c));
    while ((reg32_read(LINFLEXD1_UARTSR) & UARTSR_DTF) == 0UL)
    {
        /* wait until the character is sent */
    }
    reg32_write(LINFLEXD1_UARTSR, UARTSR_DTF);   /* write 1 to clear */
}
