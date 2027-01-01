/*
 * main.c - buttons, potentiometer, RGB LED and CAN example for the
 * DEVKIT-MPC5744P
 *
 *  - SW1 toggles the blue LED, SW2 toggles the red LED (once per press)
 *  - the potentiometer (ADC1_AN6) sets the brightness of the green LED:
 *    the 12 bit ADC result is cast to the 8 bit duty cycle of the LED's PWM
 *  - every 10 ms the buttons, the potentiometer and the LEDs are sent in
 *    CAN message DEVKIT_IO (0x120), described in Buttons_Pot_CAN_MPC5744P.dbc
 *  - an XCP server on CAN (commands 0x7E0, responses and DAQ 0x7E1) lets an
 *    XCP master read the same values, by polling (SHORT_UPLOAD) or as DAQ
 *    lists on the event "10ms". "make a2l" writes the A2L file for it.
 *
 * Test HW:   DEVKIT-MPC5744P
 * CAN:       500 kbit/s on the board's CAN connector (FlexCAN_0, PB0/PB1)
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "derivative.h"
#include "project.h"
#include "mode_entry.h"
#include "board.h"
#include "adc.h"
#include "buttons.h"
#include "can.h"
#include "led.h"
#include "xcp_port.h"

extern void xcptn_xmpl(void);          /* MPC57xx__Interrupt_Init.c */

/* The latest inputs and outputs, named as the signals of the DBC file. The
 * XCP master can read them: XCP_MEAS also records each one in the
 * xcp_symbols section with the name of its DAQ event, for the A2L file. */
volatile uint8_t  XCP_MEAS(button1, XCP_EVENT_10MS);        /* SW1: 1 pressed */
volatile uint8_t  XCP_MEAS(button2, XCP_EVENT_10MS);        /* SW2: 1 pressed */
volatile uint8_t  XCP_MEAS(led_blue, XCP_EVENT_10MS);       /* 1 on */
volatile uint8_t  XCP_MEAS(led_red, XCP_EVENT_10MS);        /* 1 on */
volatile uint16_t XCP_MEAS(potentiometer, XCP_EVENT_10MS);  /* ADC1_AN6, 0..4095 */
volatile uint8_t  XCP_MEAS(led_green_duty, XCP_EVENT_10MS); /* 0..255 */

/* The potentiometer has more resolution (12 bit) than the PWM of the green
 * LED (8 bit): keep the most significant bits, so that the whole turn of
 * the potentiometer is the whole brightness range. */
static uint8_t duty_from_adc(uint16_t raw)
{
    return (uint8_t)(raw >> (ADC_BITS - 8U));
}

/* Pack message DEVKIT_IO, layout in board.h and the DBC file */
static void pack_devkit_io(uint8_t msg[CAN_DLC_DEVKIT_IO], uint8_t bits,
                           uint16_t raw, uint8_t duty)
{
    msg[0] = bits;
    msg[1] = (uint8_t)(raw >> 8);      /* most significant byte first */
    msg[2] = (uint8_t)(raw & 0xFFU);
    msg[3] = duty;
}

/* Clocks of the peripherals in use: on in every run mode */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000;    /* gate off clock for all RUN modes */
    MC_ME.RUN_PC[1].R = 0x000000FE;    /* enable peri clock for all RUN modes */

    MC_ME.PCTL30.B.RUN_CFG = 0x1;      /* PIT_0: PWM and 10 ms tick */
    MC_ME.PCTL79.B.RUN_CFG = 0x1;      /* FlexCAN_0 */
    MC_ME.PCTL126.B.RUN_CFG = 0x1;     /* ADC_1 */
}

__attribute__ ((section(".text")))
int main(void)
{
    uint8_t msg[CAN_DLC_DEVKIT_IO];
    uint32_t tick;
    uint16_t raw;
    uint8_t duty;
    uint8_t bits;

    xcptn_xmpl();           /* exception vectors, INTC, interrupts enabled */

    peri_clock_gating();    /* takes effect at the mode transition below */
    system160mhz();         /* sysclk = 160 MHz */

    buttons_init();
    adc_init();
    led_init();             /* starts the PWM interrupt and the 10 ms tick */
    can_init(CAN_ID_XCP_CMD);
    xcp_port_init();

    tick = led_ticks();
    for (;;) {
        while (led_ticks() == tick) {  /* until the next 10 ms tick: */
            xcp_port_poll();           /* answer the XCP master */
            /* Sleep until the next PWM interrupt, 156 us at most. One that
             * comes just before this only delays the loop by a PWM step. */
            __asm__ volatile ("wait" ::: "memory");
        }
        tick++;

        buttons_sample();
        if (button_was_pressed(BUTTON_SW1)) {
            led_toggle_blue();
        }
        if (button_was_pressed(BUTTON_SW2)) {
            led_toggle_red();
        }

        raw = adc_read();
        duty = duty_from_adc(raw);
        led_set_green_duty(duty);

        bits = 0;
        if (button_is_down(BUTTON_SW1)) {
            bits |= IO_BIT_SW1;
        }
        if (button_is_down(BUTTON_SW2)) {
            bits |= IO_BIT_SW2;
        }
        if (led_blue_is_on()) {
            bits |= IO_BIT_LED_BLUE;
        }
        if (led_red_is_on()) {
            bits |= IO_BIT_LED_RED;
        }

        button1 = (uint8_t)((bits & IO_BIT_SW1) != 0U);
        button2 = (uint8_t)((bits & IO_BIT_SW2) != 0U);
        led_blue = (uint8_t)((bits & IO_BIT_LED_BLUE) != 0U);
        led_red = (uint8_t)((bits & IO_BIT_LED_RED) != 0U);
        potentiometer = raw;
        led_green_duty = duty;

        pack_devkit_io(msg, bits, raw, duty);
        (void)can_send(CAN_MB_DEVKIT_IO, CAN_ID_DEVKIT_IO, msg,
                       CAN_DLC_DEVKIT_IO, 0);
        XCP_EVENT(XCP_EVENT_10MS);     /* DAQ lists of the XCP master */
    }

    return 0;
}
