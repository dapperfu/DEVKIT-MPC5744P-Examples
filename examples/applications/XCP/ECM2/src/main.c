/*
 * main.c - ECM2: XCP server on CAN with a square wave as its measurement
 *
 * The signal task computes, every 50 ms,
 *   squareSignal = squareOffset + squareAmplitude  for the first
 *                  squareDutyCycle percent of each period of
 *                  1 / squareFrequency, squareOffset - squareAmplitude after
 * The four parameters are XCP calibration objects (CHARACTERISTIC), the
 * signal is an XCP measurement on the event "50ms". See ../README.md.
 *
 * FreeRTOS tasks:
 *  - xcp:    XCP server on CAN (commands 0x7E2, responses and DAQ 0x7E3),
 *            answers each command as it arrives
 *  - signal: every SIGNAL_PERIOD_MS (50 ms): the square wave, XCP event "50ms"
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

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/* Calibration parameters (RAM: these values again after a reset) */
volatile float squareAmplitude = 1.0f;  /* half of peak to peak, signal units */
volatile float squareFrequency = 0.5f;  /* Hz; 0 holds the phase */
volatile float squareOffset = 0.0f;     /* DC offset, signal units */
volatile float squareDutyCycle = 50.0f; /* % of the period at the high level */

volatile float XCP_CAL(squareAmplitude);
volatile float XCP_CAL(squareFrequency);
volatile float XCP_CAL(squareOffset);
volatile float XCP_CAL(squareDutyCycle);

/* Measurements, written by the signal task */
volatile float XCP_MEAS(squareSignal, XCP_EVENT_SIGNAL);  /* the wave */
volatile float XCP_MEAS(squarePhase, XCP_EVENT_SIGNAL);   /* 0..1, one period */

static uint16_t event_signal;

static void signal_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    float phase = 0.0f;
    float value;

    (void)arg;
    for (;;) {
        if ((phase * 100.0f) < squareDutyCycle) {
            value = squareOffset + squareAmplitude;
        } else {
            value = squareOffset - squareAmplitude;
        }

        taskENTER_CRITICAL();
        squareSignal = value;
        squarePhase = phase;
        taskEXIT_CRITICAL();

        /* Blue LED while the wave is at its high level */
        io_leds(value > squareOffset ? LED_BLUE : 0U);

        xcp_event(event_signal);

        phase += squareFrequency * SIGNAL_DT;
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
