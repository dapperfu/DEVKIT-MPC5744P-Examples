/* linflexd.c - LINFlexD_0 and LINFlexD_1 as interrupt-driven UARTs, 8 data
 * bits. MPC5744PRM chapter 52.
 * Implements: HIL-SRS-014 */
#include "FreeRTOS.h"
#include "task.h"
#include "MPC5744P.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"
#include "linflexd.h"

#define LINCR1_INIT     0x0081UL
#define LINCR1_RUN      0x0080UL
#define UARTCR_8BIT     0x0033UL    /* RxEn, TxEn, WL0, UART */
#define UARTCR_PCE      0x0004UL
#define UARTCR_PC0      0x0008UL
#define SR_DTF          0x0002UL
#define SR_DRF          0x0004UL
#define SR_RMB          0x0200UL
#define SR_BOF          0x0080UL
#define SR_FEF          0x0100UL
#define SR_PE           0x3C00UL
#define IER_DTIE        0x0002UL
#define IER_DRIE        0x0004UL
#define IER_BOIE        0x0080UL
#define IER_FEIE        0x0100UL

typedef struct {
    uint8_t buf[UART_RING];
    volatile uint32_t head;
    volatile uint32_t tail;
} ring_t;

uart_stat_t uart_stat[UARTS];

static volatile struct LINFlexD_tag *const regs[UARTS] =
    { &LINFlexD_0, &LINFlexD_1 };
static ring_t txr[UARTS];
static ring_t rxr[UARTS];
static volatile uint32_t sending[UARTS];
static TaskHandle_t waiting[UARTS];

int uart_config_ok(uint32_t baud, uint32_t parity, uint32_t stop_bits)
{
    return ((baud >= 1200U) && (baud <= 1000000U) && (parity <= 2U) &&
            (stop_bits >= 1U) && (stop_bits <= 2U)) ? 1 : 0;
}

int uart_config(uint32_t port, uint32_t baud, uint32_t parity,
                uint32_t stop_bits)
{
    volatile struct LINFlexD_tag *lin = regs[port];
    uint32_t div16;                 /* LFDIV in sixteenths */
    uint32_t cr = UARTCR_8BIT;

    if (uart_config_ok(baud, parity, stop_bits) == 0) {
        return -1;
    }
    div16 = (HZ_LIN + (baud / 2U)) / baud;
    if (parity != (uint32_t)UART_NONE) {
        cr |= UARTCR_PCE | ((parity == (uint32_t)UART_ODD) ? UARTCR_PC0 : 0U);
    }
    cr |= (stop_bits - 1U) << 17;   /* SBUR */

    taskENTER_CRITICAL();
    lin->LINIER.R = 0U;
    lin->LINCR1.R = LINCR1_INIT;
    while ((lin->LINSR.R & 0xF000U) != 0x1000U) {
    }
    lin->UARTCR.R = 1U;             /* UART first: it unlocks the rest */
    lin->UARTCR.R = cr;
    lin->GCR.R = (stop_bits == 2U) ? 2U : 0U;
    lin->LINFBRR.R = div16 & 0xFU;
    lin->LINIBRR.R = div16 >> 4;
    lin->UARTSR.R = 0xFFFFU;
    txr[port].head = txr[port].tail = 0U;
    rxr[port].head = rxr[port].tail = 0U;
    sending[port] = 0U;
    if (port == 0U) {
        pad_periph_out(PAD_LIN0_TX, 1U);
        pad_input(PAD_LIN0_RX, 2U);
        pad_route(IMCR_LIN0_RX, SSS_LIN0_RX);
    } else {
        pad_periph_out(PAD_LIN1_TX, 1U);
        pad_input(PAD_LIN1_RX, 2U);
        pad_route(IMCR_LIN1_RX, SSS_LIN1_RX);
    }
    irq_enable(376U + (4U * port), 3U);
    irq_enable(377U + (4U * port), 3U);
    irq_enable(378U + (4U * port), 3U);
    lin->LINCR1.R = LINCR1_RUN;
    lin->LINIER.R = IER_DRIE | IER_DTIE | IER_BOIE | IER_FEIE;
    taskEXIT_CRITICAL();
    return 0;
}

uint32_t uart_write(uint32_t port, const uint8_t *buf, uint32_t len)
{
    uint32_t n = 0U;

    taskENTER_CRITICAL();
    while ((n < len) && ((txr[port].head - txr[port].tail) < UART_RING)) {
        txr[port].buf[txr[port].head % UART_RING] = buf[n];
        txr[port].head++;
        n++;
    }
    if ((sending[port] == 0U) && (txr[port].head != txr[port].tail)) {
        sending[port] = 1U;
        regs[port]->BDRL.B.DATA0 = txr[port].buf[txr[port].tail % UART_RING];
        txr[port].tail++;
    }
    taskEXIT_CRITICAL();
    return n;
}

int uart_getc(uint32_t port)
{
    int c;

    if (rxr[port].head == rxr[port].tail) {
        return -1;
    }
    c = rxr[port].buf[rxr[port].tail % UART_RING];
    rxr[port].tail++;
    return c;
}

void uart_flush(uint32_t port)
{
    rxr[port].tail = rxr[port].head;
}

void uart_notify(uint32_t port, void *task)
{
    waiting[port] = (TaskHandle_t)task;
}

static void rx_isr(uint32_t port)
{
    BaseType_t woken = pdFALSE;
    uint32_t sr = regs[port]->UARTSR.R;

    uart_stat[port].rx_irqs++;
    if ((sr & SR_DRF) != 0U) {
        uint8_t c = regs[port]->BDRM.B.DATA4;

        if ((sr & SR_PE) != 0U) {
            uart_stat[port].parity++;
        }
        regs[port]->UARTSR.R = SR_DRF | SR_RMB | (sr & SR_PE);
        uart_stat[port].rx++;
        if ((rxr[port].head - rxr[port].tail) < UART_RING) {
            rxr[port].buf[rxr[port].head % UART_RING] = c;
            rxr[port].head++;
        } else {
            uart_stat[port].overflow++;
        }
        if (waiting[port] != NULL) {
            vTaskNotifyGiveFromISR(waiting[port], &woken);
        }
    }
    portYIELD_FROM_ISR(woken);
}

static void tx_isr(uint32_t port)
{
    uart_stat[port].tx_irqs++;
    if ((regs[port]->UARTSR.R & SR_DTF) != 0U) {
        regs[port]->UARTSR.R = SR_DTF;
        uart_stat[port].tx++;
        if (txr[port].head != txr[port].tail) {
            regs[port]->BDRL.B.DATA0 = txr[port].buf[txr[port].tail % UART_RING];
            txr[port].tail++;
        } else {
            sending[port] = 0U;
        }
    }
}

static void err_isr(uint32_t port)
{
    uint32_t sr = regs[port]->UARTSR.R & (SR_BOF | SR_FEF);

    regs[port]->UARTSR.R = sr;
    if ((sr & SR_BOF) != 0U) {
        uart_stat[port].overflow++;
    }
    if ((sr & SR_FEF) != 0U) {
        uart_stat[port].framing++;
    }
}

void uart0_rx_isr(void) { rx_isr(0U); }
void uart0_tx_isr(void) { tx_isr(0U); }
void uart0_err_isr(void) { err_isr(0U); }
void uart1_rx_isr(void) { rx_isr(1U); }
void uart1_tx_isr(void) { tx_isr(1U); }
void uart1_err_isr(void) { err_isr(1U); }
