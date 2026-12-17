/*
 * main.c - FreeRTOS, UART, CAN, ADC and XCP example for the DEVKIT-MPC5744P
 *
 * Three FreeRTOS tasks:
 *  - counter: every second, sends an 8 bit counter as text on the UART and
 *             as CAN message 0x100, then counts up (wraps from 255 to 0)
 *  - adc:     every 100 ms, reads the potentiometer (ADC1_AN6), shows it as
 *             a colour of the RGB LED and sends CAN message 0x101 with the
 *             LED colour and the raw value
 *  - xcp:     XCP server on CAN (commands 0x7E0, responses and DAQ 0x7E1).
 *             counter, adc_raw and led_color can be read by polling
 *             (SHORT_UPLOAD) or as DAQ lists on the events "1s" and "100ms".
 *             led_red_enable, led_green_enable and led_blue_enable are
 *             characteristics: write 0 to turn that LED colour off, 1 on.
 *
 * Test HW:   DEVKIT-MPC5744P
 * Terminal:  19200, 8N1, no flow control (OpenSDA virtual serial port)
 * CAN:       500 kbit/s on the board's CAN connector (FlexCAN_0, PB0/PB1)
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"
#include "board.h"
#include "uart.h"
#include "can.h"
#include "adc.h"
#include "xcp_port.h"

#define COUNTER_PERIOD_MS   1000U
#define ADC_PERIOD_MS       100U
#define TASK_STACK_WORDS    512U

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/* The values the XCP master can read. XCP_MEAS also records each one in
 * the xcp_symbols section with the name of its DAQ event. */
volatile uint8_t  XCP_MEAS(counter, "1s");       /* counts up every second */
volatile uint16_t XCP_MEAS(adc_raw, "100ms");    /* ADC1_AN6, 0..4095 */
volatile uint8_t  XCP_MEAS(led_color, "100ms");  /* LED_RED | LED_GREEN | LED_BLUE */

/* LED enables: the XCP master writes 0 to turn a colour of the RGB LED off,
 * 1 to let the potentiometer drive it (in RAM: 1 again after a reset). */
volatile uint8_t led_red_enable = 1U;
volatile uint8_t led_green_enable = 1U;
volatile uint8_t led_blue_enable = 1U;

volatile uint8_t XCP_CAL(led_red_enable);
volatile uint8_t XCP_CAL(led_green_enable);
volatile uint8_t XCP_CAL(led_blue_enable);

/* The colour with the disabled components removed */
static uint8_t led_mask(uint8_t color)
{
    if (led_red_enable == 0U) {
        color &= (uint8_t)~LED_RED;
    }
    if (led_green_enable == 0U) {
        color &= (uint8_t)~LED_GREEN;
    }
    if (led_blue_enable == 0U) {
        color &= (uint8_t)~LED_BLUE;
    }
    return color;
}

/* Write "counter=<n>\r\n" into buf, return its length */
static uint32_t format_counter(char *buf, uint8_t value)
{
    static const char prefix[] = "counter=";
    uint32_t n = 0;
    uint32_t i;

    for (i = 0; prefix[i] != '\0'; i++) {
        buf[n++] = prefix[i];
    }
    if (value >= 100U) {
        buf[n++] = (char)('0' + (value / 100U));
    }
    if (value >= 10U) {
        buf[n++] = (char)('0' + ((value / 10U) % 10U));
    }
    buf[n++] = (char)('0' + (value % 10U));
    buf[n++] = '\r';
    buf[n++] = '\n';
    return n;
}

static void counter_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    char line[16];
    uint8_t value;

    (void)arg;
    for (;;) {
        value = counter;

        uart_write(line, format_counter(line, value));
        (void)can_send(CAN_MB_COUNTER, CAN_ID_COUNTER, &value, 1);
        XCP_EVENT("1s");

        vTaskDelayUntil(&wake, pdMS_TO_TICKS(COUNTER_PERIOD_MS));
        counter = (uint8_t)(value + 1U);
    }
}

static void adc_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    uint8_t msg[3];
    uint16_t raw;
    uint8_t color;

    (void)arg;
    for (;;) {
        raw = adc_read();
        color = led_mask(led_color_from_adc(raw));
        led_set(color);

        /* Both values change together for XCP */
        taskENTER_CRITICAL();
        adc_raw = raw;
        led_color = color;
        taskEXIT_CRITICAL();

        msg[0] = color;
        msg[1] = (uint8_t)(raw >> 8);
        msg[2] = (uint8_t)(raw & 0xFFU);
        (void)can_send(CAN_MB_ADC, CAN_ID_ADC, msg, 3);
        XCP_EVENT("100ms");

        vTaskDelayUntil(&wake, pdMS_TO_TICKS(ADC_PERIOD_MS));
    }
}

/* Clocks of the peripherals in use: on in every run mode */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000;    /* gate off clock for all RUN modes */
    MC_ME.RUN_PC[1].R = 0x000000FE;    /* enable peri clock for all RUN modes */

    MC_ME.PCTL30.B.RUN_CFG = 0x1;      /* PIT_0: FreeRTOS tick */
    MC_ME.PCTL79.B.RUN_CFG = 0x1;      /* FlexCAN_0 */
    MC_ME.PCTL91.B.RUN_CFG = 0x1;      /* LINFlexD_1 */
    MC_ME.PCTL126.B.RUN_CFG = 0x1;     /* ADC_1 */
}

/* Red LED, interrupts off, stop */
static void fatal(void)
{
    taskDISABLE_INTERRUPTS();
    led_set(LED_RED);
    for (;;) {
    }
}

void vApplicationMallocFailedHook(void)
{
    fatal();
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    fatal();
}

__attribute__ ((section(".text")))
int main(void)
{
    /* Exception vectors and INTC in software vector mode. Interrupts stay
     * disabled until the scheduler starts the first task. */
    SetIVPR((unsigned int)&VTABLE);
    InitINTC();

    peri_clock_gating();    /* takes effect at the mode transition below */
    system160mhz();         /* sysclk = 160 MHz */

    led_init();
    uart_init();
    adc_init();

    uart_puts("\r\nFreeRTOS_XCP_MPC5744P: counter on UART and CAN 0x100, "
              "ADC on CAN 0x101, XCP on CAN 0x7E0/0x7E1\r\n");

    if (can_init(CAN_ID_XCP_CMD) != 0) {
        fatal();
    }
    if (xcp_port_start(tskIDLE_PRIORITY + 3U) != 0) {
        fatal();
    }
    if (xTaskCreate(counter_task, "counter", TASK_STACK_WORDS, NULL,
                    tskIDLE_PRIORITY + 2U, NULL) != pdPASS) {
        fatal();
    }
    if (xTaskCreate(adc_task, "adc", TASK_STACK_WORDS, NULL,
                    tskIDLE_PRIORITY + 1U, NULL) != pdPASS) {
        fatal();
    }

    vTaskStartScheduler();  /* does not return */

    fatal();
    return 0;
}
