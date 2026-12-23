/*
 * main.c - ECM1: XCP server on CAN with a sine wave as its measurement
 *
 * The signal task computes, every 50 ms,
 *   sineSignal = sineOffset + sineAmplitude * sin(2 pi sineFrequency t)
 * The three parameters are XCP calibration objects (CHARACTERISTIC), the
 * signal is an XCP measurement on the event "50ms". See ../README.md.
 *
 * FreeRTOS tasks:
 *  - xcp:    XCP server on CAN (commands 0x7E0, responses and DAQ 0x7E1),
 *            answers each command as it arrives
 *  - signal: every SIGNAL_PERIOD_MS (50 ms): the sine wave, XCP event "50ms"
 *
 * Test HW:   DEVKIT-MPC5744P
 * CAN:       500 kbit/s on the board's CAN connector (FlexCAN_0, PB0/PB1)
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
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

#define SIGNAL_RATE         pdMS_TO_TICKS(SIGNAL_PERIOD_MS)
#define SIGNAL_DT           ((float)SIGNAL_PERIOD_MS / 1000.0f)  /* s */
#define TASK_STACK_WORDS    512U

#define PI_F                3.14159265f

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/* Calibration parameters (RAM: these values again after a reset) */
volatile float sineAmplitude = 1.0f;    /* peak, signal units */
volatile float sineFrequency = 0.5f;    /* Hz; 0 holds the phase */
volatile float sineOffset = 0.0f;       /* DC offset, signal units */

volatile float XCP_CAL(sineAmplitude);
volatile float XCP_CAL(sineFrequency);
volatile float XCP_CAL(sineOffset);

/* Measurements, written by the signal task */
volatile float XCP_MEAS(sineSignal, XCP_EVENT_SIGNAL);  /* the wave */
volatile float XCP_MEAS(sinePhase, XCP_EVENT_SIGNAL);   /* 0..1, one period */

static uint16_t event_signal;

/* sin(2 pi phase) for phase in [0, 1): odd polynomial on [-pi/2, pi/2],
 * error below 1e-5; no libm needed */
static float sin_turns(float phase)
{
    float x;
    float x2;

    if (phase >= 0.5f) {
        phase -= 1.0f;              /* [-0.5, 0.5) */
    }
    x = 2.0f * PI_F * phase;        /* [-pi, pi) */
    if (x > PI_F / 2.0f) {
        x = PI_F - x;
    } else if (x < -PI_F / 2.0f) {
        x = -PI_F - x;
    }
    x2 = x * x;
    return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f))));
}

static void signal_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    float phase = 0.0f;
    float value;

    (void)arg;
    for (;;) {
        value = sineOffset + sineAmplitude * sin_turns(phase);

        taskENTER_CRITICAL();
        sineSignal = value;
        sinePhase = phase;
        taskEXIT_CRITICAL();

        /* Green LED while the wave is above its offset */
        io_leds(value > sineOffset ? LED_GREEN : 0U);

        xcp_event(event_signal);

        phase += sineFrequency * SIGNAL_DT;
        phase -= (float)(int32_t)phase;     /* keep [0, 1) */
        if (phase < 0.0f) {
            phase += 1.0f;
        }
        vTaskDelayUntil(&wake, SIGNAL_RATE);
    }
}

/* Clocks of the peripherals in use: on in every run mode */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000;    /* gate off clock for all RUN modes */
    MC_ME.RUN_PC[1].R = 0x000000FE;    /* enable peri clock for all RUN modes */

    MC_ME.PCTL30.B.RUN_CFG = 0x1;      /* PIT_0: FreeRTOS tick */
    MC_ME.PCTL79.B.RUN_CFG = 0x1;      /* FlexCAN_0 */
    MC_ME.PCTL126.B.RUN_CFG = 0x1;     /* ADC_1: io_init() starts it */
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
    event_signal = xcp_event_by_name(XCP_EVENT_SIGNAL);

    start_task(signal_task, "signal", tskIDLE_PRIORITY + 2U);

    vTaskStartScheduler();  /* does not return */

    fatal();
    return 0;
}
