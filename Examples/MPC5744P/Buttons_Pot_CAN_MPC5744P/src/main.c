/*
 * main.c - buttons, potentiometer, RGB LED and CAN example for the
 * DEVKIT-MPC5744P
 *
 *  - SW1 toggles the blue LED, SW2 toggles the red LED (once per press)
 *  - the potentiometer (ADC1_AN6) sets the brightness of the green LED:
 *    the 12 bit ADC result is cast to the 8 bit duty cycle of the LED's PWM
 *  - every 10 ms the buttons, the potentiometer and the LEDs are sent in
 *    CAN message DEVKIT_IO (0x120), described in Buttons_Pot_CAN_MPC5744P.dbc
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

extern void xcptn_xmpl(void);          /* MPC57xx__Interrupt_Init.c */

/* The latest inputs and outputs, as sent on CAN (watch them in a debugger) */
volatile uint16_t pot_raw;             /* potentiometer, 0..4095 */
volatile uint8_t  green_duty;          /* green LED, 0..255 */
volatile uint8_t  io_bits;             /* IO_BIT_SW1 | IO_BIT_SW2 | IO_BIT_LED_* */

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
    can_init();
    led_init();             /* starts the PWM interrupt and the 10 ms tick */

    tick = led_ticks();
    for (;;) {
        while (led_ticks() == tick) {  /* wait for the next 10 ms tick */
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

        pot_raw = raw;
        green_duty = duty;
        io_bits = bits;

        pack_devkit_io(msg, bits, raw, duty);
        (void)can_send(CAN_ID_DEVKIT_IO, msg, CAN_DLC_DEVKIT_IO);
    }

    return 0;
}
