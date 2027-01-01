/*
 * main.c - the three LEDs of the DEVKIT-MPC5744P blink under FreeRTOS at
 * rates that an XCP master sets; a sine, a square and a sawtooth wave, the
 * buttons and the potentiometer can be read over XCP
 *
 * Each colour of the RGB LED has two XCP parameters: <colour>_rate, the
 * time from one change of the LED to the next in ticks (1 tick = 1 ms),
 * and <colour>_enabled. Each wave has one: <wave>_freq, in Hz. See
 * description.txt.
 *
 * FreeRTOS tasks:
 *  - blink: every tick, switches the LEDs as their parameters say
 *  - loop:  the XCP loop, every XCP_LOOP_PERIOD_MS (10 ms): reads the
 *           buttons and the potentiometer, computes the waves; XCP event
 *           "10ms"; sends the waves in CAN message 0x170
 *  - xcp:   XCP server on CAN (commands 0x7E0, responses and DAQ 0x7E1)
 *
 * Test HW:   DEVKIT-MPC5744P
 * CAN:       500 kbit/s on the board's CAN connector (FlexCAN_0, PB0/PB1)
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include <math.h>
#include <stdbool.h>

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
#define TASK_STACK_WORDS    512U

/* The waves: one sample per run of the XCP loop, so at most half its rate */
#define WAVE_DT             ((float)XCP_LOOP_PERIOD_MS / 1000.0f)   /* s */
#define WAVE_FREQ_MAX       (0.5f / WAVE_DT)                        /* Hz */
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
 * A rate is the time from one change of the LED to the next, in ticks: the
 * LED is on for that long, then off for that long. A rate of 0 is taken as
 * 1. A LED that is not enabled is off.
 */
volatile TickType_t blue_rate = pdMS_TO_TICKS(1000U);
volatile bool       blue_enabled = true;
volatile TickType_t green_rate = pdMS_TO_TICKS(500U);
volatile bool       green_enabled = true;
volatile TickType_t red_rate = pdMS_TO_TICKS(250U);
volatile bool       red_enabled = true;

/* Frequency of each wave in Hz, 0 (the wave stands still) to WAVE_FREQ_MAX */
volatile float      sine_freq = 1.0f;
volatile float      square_freq = 1.0f;
volatile float      sawtooth_freq = 1.0f;

volatile TickType_t XCP_CAL(blue_rate);
volatile bool       XCP_CAL(blue_enabled);
volatile TickType_t XCP_CAL(green_rate);
volatile bool       XCP_CAL(green_enabled);
volatile TickType_t XCP_CAL(red_rate);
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
    volatile TickType_t *rate;
    volatile bool       *enabled;
    volatile bool       *led;       /* its state, for XCP */
    uint8_t              color;     /* LED_... */
    TickType_t           changed;   /* tick of its last change */
} blink_t;

static blink_t blinks[] = {
    { &blue_rate,  &blue_enabled,  &blue_led,  LED_BLUE,  0 },
    { &green_rate, &green_enabled, &green_led, LED_GREEN, 0 },
    { &red_rate,   &red_enabled,   &red_led,   LED_RED,   0 },
};

#define BLINK_COUNT    (sizeof blinks / sizeof blinks[0])

static uint16_t event_loop;

/*
 * The parameters are read every tick, so a new rate or a cleared enable
 * acts at once, also on a LED that waits out a long rate.
 */
static void blink_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    TickType_t now;
    TickType_t rate;
    blink_t *b;
    uint8_t color = 0;
    uint32_t i;

    (void)arg;
    for (;;) {
        now = wake;
        for (i = 0; i < BLINK_COUNT; i++) {
            b = &blinks[i];
            rate = *b->rate;
            if (rate == 0U) {
                rate = 1U;
            }

            if (!*b->enabled) {
                color &= (uint8_t)~b->color;
                b->changed = now - rate;    /* lights when it is enabled */
            } else if ((now - b->changed) >= rate) {
                color ^= b->color;
                b->changed = now;
            }
            *b->led = (color & b->color) != 0U;
        }
        io_leds(color);

        vTaskDelayUntil(&wake, BLINK_RATE);
    }
}

/*
 * Advance a phase, in periods (0 to 1), by one run of the XCP loop. It only
 * moves on from where it is, so a new frequency makes no jump in the wave. A
 * frequency that is negative or no number is taken as 0, one above
 * WAVE_FREQ_MAX as WAVE_FREQ_MAX.
 */
static float wave_phase(float phase, float freq)
{
    if (!(freq > 0.0f)) {
        freq = 0.0f;
    } else if (freq > WAVE_FREQ_MAX) {
        freq = WAVE_FREQ_MAX;
    }
    phase += freq * WAVE_DT;
    return (phase >= 1.0f) ? (phase - 1.0f) : phase;
}

/* A wave as a signed 16 bit number, most significant byte first */
static void put_wave(uint8_t *data, float wave)
{
    uint16_t counts = (uint16_t)(int16_t)(wave * WAVE_CAN_SCALE);

    data[0] = (uint8_t)(counts >> 8);
    data[1] = (uint8_t)counts;
}

/* The XCP loop: waves and inputs, the DAQ lists of its event, message 0x170 */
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
    uint8_t data[6];

    (void)arg;
    for (;;) {
        buttons = io_debounce(io_buttons_raw());
        pot = io_pot();

        sine_now = sinf(TWO_PI * sine_phase);
        square_now = (square_phase < 0.5f) ? 1.0f : -1.0f;
        sawtooth_now = (2.0f * sawtooth_phase) - 1.0f;
        sine_phase = wave_phase(sine_phase, sine_freq);
        square_phase = wave_phase(square_phase, square_freq);
        sawtooth_phase = wave_phase(sawtooth_phase, sawtooth_freq);

        /* The values change together for XCP */
        taskENTER_CRITICAL();
        button1 = (buttons & IO_SW1) != 0U;
        button2 = (buttons & IO_SW2) != 0U;
        potentiometer = pot;
        sine = sine_now;
        square = square_now;
        sawtooth = sawtooth_now;
        taskEXIT_CRITICAL();

        xcp_event(event_loop);

        put_wave(&data[0], sine_now);
        put_wave(&data[2], square_now);
        put_wave(&data[4], sawtooth_now);
        (void)can_send(CAN_MB_WAVEFORMS, CAN_ID_WAVEFORMS, data, sizeof data);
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
