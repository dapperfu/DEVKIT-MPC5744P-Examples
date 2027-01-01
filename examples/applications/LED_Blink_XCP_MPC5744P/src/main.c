/*
 * main.c - the three LEDs of the DEVKIT-MPC5744P blink under FreeRTOS at
 * rates that an XCP master sets; a sine, a square and a sawtooth wave, the
 * buttons and the potentiometer can be read over XCP
 *
 * Each colour of the RGB LED has two XCP parameters: <colour>_rate, in Hz,
 * and <colour>_enabled. Each wave has one: <wave>_freq, in Hz. See
 * description.txt.
 *
 * FreeRTOS tasks:
 *  - blink: every tick, switches the LEDs as their parameters say
 *  - loop:  the XCP loop, every XCP_LOOP_PERIOD_MS (10 ms): reads the
 *           buttons and the potentiometer, computes the waves; XCP event
 *           "10ms"; sends the waves in CAN message 0x170, the LEDs, the
 *           buttons and the potentiometer in 0x171
 *  - xcp:   XCP server on CAN (commands 0x7E0, responses and DAQ 0x7E1)
 *
 * Test HW:   DEVKIT-MPC5744P
 * CAN:       500 kbit/s on the board's CAN connector (FlexCAN_0, PB0/PB1)
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"
#include "board.h"
#include "io.h"
#include "can.h"
#include "xcp_port.h"

/* Nominal rate of the XCP loop: the time from one run to the next */
#define XCP_LOOP_RATE       pdMS_TO_TICKS(XCP_LOOP_PERIOD_MS)

#define BLINK_RATE          ((TickType_t)1U)    /* the blink task: every tick */
#define BLINK_DT            (1.0f / (float)configTICK_RATE_HZ)      /* s */
#define TASK_STACK_WORDS    512U

/* The waves: one sample per run of the XCP loop, so at most 50 Hz */
#define WAVE_DT             ((float)XCP_LOOP_PERIOD_MS / 1000.0f)   /* s */
#define WAVE_CAN_SCALE      10000.0f    /* counts per 1.0 in message 0x170 */
#define TWO_PI              6.28318531f

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/*
 * Parameters: the XCP master can change them while the program runs (in
 * RAM: they are these values again after a reset). Each is defined with
 * its value and then named to XCP_CAL.
 *
 * A rate is in blinks per second (Hz), 0 (the LED stays as it is) to 500. The
 * LED is on for half of each period: at 1 Hz on for 0.5 s, off for 0.5 s. A
 * LED that is not enabled is off.
 */
volatile float      blue_rate = 0.5f;
volatile bool       blue_enabled = true;
volatile float      green_rate = 1.0f;
volatile bool       green_enabled = true;
volatile float      red_rate = 2.0f;
volatile bool       red_enabled = true;

/* Frequency of each wave in Hz, 0 (the wave stands still) to 50 */
volatile float      sine_freq = 1.0f;
volatile float      square_freq = 1.0f;
volatile float      sawtooth_freq = 1.0f;

volatile float      XCP_CAL(blue_rate);
volatile bool       XCP_CAL(blue_enabled);
volatile float      XCP_CAL(green_rate);
volatile bool       XCP_CAL(green_enabled);
volatile float      XCP_CAL(red_rate);
volatile bool       XCP_CAL(red_enabled);
volatile float      XCP_CAL(sine_freq);
volatile float      XCP_CAL(square_freq);
volatile float      XCP_CAL(sawtooth_freq);

/*
 * Read only objects: the XCP master can read them, by polling or as a DAQ
 * list on the event of the XCP loop. XCP_MEAS also records each one in the
 * xcp_symbols section with the name of that event.
 */

/* The waves, -1.0 to 1.0, written by the XCP loop */
volatile float    XCP_MEAS(sine, XCP_EVENT_LOOP);
volatile float    XCP_MEAS(square, XCP_EVENT_LOOP);
volatile float    XCP_MEAS(sawtooth, XCP_EVENT_LOOP);

/* Inputs, written by the XCP loop */
volatile bool     XCP_MEAS(button1, XCP_EVENT_LOOP);        /* SW1, debounced: true pressed */
volatile bool     XCP_MEAS(button2, XCP_EVENT_LOOP);        /* SW2, debounced: true pressed */
volatile uint16_t XCP_MEAS(potentiometer, XCP_EVENT_LOOP);  /* ADC1_AN6, 0..4095 */

/* The LEDs, written by the blink task: true on */
volatile bool     XCP_MEAS(blue_led, XCP_EVENT_LOOP);
volatile bool     XCP_MEAS(green_led, XCP_EVENT_LOOP);
volatile bool     XCP_MEAS(red_led, XCP_EVENT_LOOP);

/* One colour of the RGB LED */
typedef struct {
    volatile float      *rate;      /* Hz */
    volatile bool       *enabled;
    volatile bool       *led;       /* its state, for XCP */
    uint8_t              color;     /* LED_... */
    float                phase;     /* in periods, 0 to 1 */
} blink_t;

static blink_t blinks[] = {
    { &blue_rate,  &blue_enabled,  &blue_led,  LED_BLUE,  0.0f },
    { &green_rate, &green_enabled, &green_led, LED_GREEN, 0.0f },
    { &red_rate,   &red_enabled,   &red_led,   LED_RED,   0.0f },
};

#define BLINK_COUNT    (sizeof blinks / sizeof blinks[0])

static uint16_t event_loop;

/*
 * Advance a phase, in periods (0 to 1), by dt seconds. It only moves on from
 * where it is, so a new frequency makes no jump. A frequency (Hz) that is
 * negative or no number is taken as 0, one above half the rate of the calls
 * as that.
 */
static float advance(float phase, float freq, float dt)
{
    uint32_t bits;
    float step;

    /* By its bits: the float unit of the core computes with a NaN as if it
     * were a large number. Above infinity are the NaNs and the sign bit. */
    memcpy(&bits, &freq, sizeof bits);
    step = (bits > 0x7F800000U) ? 0.0f : (freq * dt);
    if (step > 0.5f) {
        step = 0.5f;
    }
    phase += step;
    return (phase >= 1.0f) ? (phase - 1.0f) : phase;
}

/*
 * The parameters are read every tick, so a new rate or a cleared enable
 * acts at once, also on a LED that blinks slowly.
 */
static void blink_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    blink_t *b;
    uint8_t color;
    uint32_t i;

    (void)arg;
    for (;;) {
        color = 0;
        for (i = 0; i < BLINK_COUNT; i++) {
            b = &blinks[i];
            if (!*b->enabled) {
                b->phase = 0.0f;            /* lights when it is enabled */
                *b->led = false;
                continue;
            }
            *b->led = b->phase < 0.5f;      /* on for the first half */
            if (b->phase < 0.5f) {
                color |= b->color;
            }
            b->phase = advance(b->phase, *b->rate, BLINK_DT);
        }
        io_leds(color);

        vTaskDelayUntil(&wake, BLINK_RATE);
    }
}

/* A wave as a signed 16 bit number, most significant byte first */
static void put_wave(uint8_t *data, float wave)
{
    uint16_t counts = (uint16_t)(int16_t)(wave * WAVE_CAN_SCALE);

    data[0] = (uint8_t)(counts >> 8);
    data[1] = (uint8_t)counts;
}

/*
 * Message 0x171 in 17 bits, so 3 bytes:
 *   byte 0          potentiometer, bits 11..4
 *   byte 1  7..4    potentiometer, bits 3..0
 *           3       SW1
 *           2..0    blue, green, red LED (LED_...)
 *   byte 2  0       SW2
 */
static void put_io(uint8_t *data, uint16_t pot, uint8_t buttons, uint8_t leds)
{
    data[0] = (uint8_t)(pot >> 4);
    data[1] = (uint8_t)((pot << 4) | ((buttons & IO_SW1) ? 0x08U : 0U) | leds);
    data[2] = (buttons & IO_SW2) ? 1U : 0U;
}

/* The XCP loop: waves and inputs, the DAQ lists of its event, CAN messages */
static void xcp_loop_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    uint8_t buttons;
    uint16_t pot;
    float sine_phase = 0.0f;
    float square_phase = 0.0f;
    float sawtooth_phase = 0.0f;
    float sine_now;
    float square_now;
    float sawtooth_now;
    uint8_t leds;
    uint8_t data[6];
    uint8_t io_data[3];

    (void)arg;
    for (;;) {
        buttons = io_debounce(io_buttons_raw());
        pot = io_pot();

        sine_now = sinf(TWO_PI * sine_phase);
        square_now = (square_phase < 0.5f) ? 1.0f : -1.0f;
        sawtooth_now = (2.0f * sawtooth_phase) - 1.0f;
        sine_phase = advance(sine_phase, sine_freq, WAVE_DT);
        square_phase = advance(square_phase, square_freq, WAVE_DT);
        sawtooth_phase = advance(sawtooth_phase, sawtooth_freq, WAVE_DT);

        /* The values change together for XCP */
        taskENTER_CRITICAL();
        button1 = (buttons & IO_SW1) != 0U;
        button2 = (buttons & IO_SW2) != 0U;
        potentiometer = pot;
        sine = sine_now;
        square = square_now;
        sawtooth = sawtooth_now;
        leds = (uint8_t)((red_led ? LED_RED : 0U) | (green_led ? LED_GREEN : 0U) |
                         (blue_led ? LED_BLUE : 0U));
        taskEXIT_CRITICAL();

        xcp_event(event_loop);

        put_wave(&data[0], sine_now);
        put_wave(&data[2], square_now);
        put_wave(&data[4], sawtooth_now);
        put_io(io_data, pot, buttons, leds);

        /* Without a bus can_send() waits for 5 ms: only once, to keep the
         * period of the loop */
        if (can_send(CAN_MB_WAVEFORMS, CAN_ID_WAVEFORMS, data, sizeof data) == 0) {
            (void)can_send(CAN_MB_IO, CAN_ID_IO, io_data, sizeof io_data);
        }
        vTaskDelayUntil(&wake, XCP_LOOP_RATE);
    }
}

/* Clocks of the peripherals in use: on in every run mode */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000;    /* gate off clock for all RUN modes */
    MC_ME.RUN_PC[1].R = 0x000000FE;    /* enable peri clock for all RUN modes */

    MC_ME.PCTL30.B.RUN_CFG = 0x1;      /* PIT_0: FreeRTOS tick */
    MC_ME.PCTL79.B.RUN_CFG = 0x1;      /* FlexCAN_0 */
    MC_ME.PCTL126.B.RUN_CFG = 0x1;     /* ADC_1 */
}

/* Red LED, interrupts off, stop */
static void fatal(void)
{
    taskDISABLE_INTERRUPTS();
    io_leds(LED_RED);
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

static void start_task(TaskFunction_t code, const char *name, UBaseType_t priority)
{
    if (xTaskCreate(code, name, TASK_STACK_WORDS, NULL, priority, NULL) != pdPASS) {
        fatal();
    }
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

    io_init();

    if (can_init(CAN_ID_XCP_CMD) != 0) {
        fatal();
    }
    if (xcp_port_start(tskIDLE_PRIORITY + 3U) != 0) {
        fatal();
    }
    event_loop = xcp_event_by_name(XCP_EVENT_LOOP);

    start_task(blink_task, "blink", tskIDLE_PRIORITY + 2U);
    start_task(xcp_loop_task, "loop", tskIDLE_PRIORITY + 1U);

    vTaskStartScheduler();  /* does not return */

    fatal();
    return 0;
}
