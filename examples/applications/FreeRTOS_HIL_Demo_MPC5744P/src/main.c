/*
 * main.c - FreeRTOS_HIL_Demo_MPC5744P: the board tests its own peripherals
 * through jumpers between its headers. See README.md.
 *
 * Test HW:   DEVKIT-MPC5744P Rev E/E1 with the harness of hardware/
 * CAN:       500 kbit/s, FlexCAN_0 on P111, FlexCAN_1 on J5 (transceiver)
 * Terminal:  115200, 8N1, binary packets (OpenSDA virtual serial port)
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 * Implements: HIL-SRS-018, HIL-SRS-020, HIL-SRS-022, HIL-SRS-023
 */
#include "FreeRTOS.h"
#include "task.h"
#include "derivative.h"
#include "project.h"
#include "mode_entry.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"
#include "flexpwm.h"
#include "etimer.h"
#include "adc.h"
#include "flexcan.h"
#include "linflexd.h"
#include "models.h"
#include "calibration.h"
#include "stimulus.h"
#include "measurements.h"
#include "hil_manager.h"
#include "comms.h"
#include "xcp_port.h"
#include "tasks_cfg.h"

extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

void task_wait(TickType_t *wake, uint32_t period_ms)
{
    if (xTaskDelayUntil(wake, pdMS_TO_TICKS(period_ms)) == pdFALSE) {
        taskENTER_CRITICAL();
        RTOS_OverrunCount++;
        taskEXIT_CRITICAL();
    }
}

/* The 1 ms tasks run from the PIT, not from the tick: with them on the tick
 * there would never be two idle ticks in a row to suppress. */
static TaskHandle_t handle[12];
enum { H_STIMULUS, H_MEASUREMENT };

void base_isr(void)                         /* vector 226 */
{
    BaseType_t woken = pdFALSE;

    pit_ack(PIT_CH_BASE);
    vTaskNotifyGiveFromISR(handle[H_STIMULUS], &woken);
    vTaskNotifyGiveFromISR(handle[H_MEASUREMENT], &woken);
    portYIELD_FROM_ISR(woken);
}

static void base_wait(void)
{
    uint32_t n = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    if (n > 1U) {
        taskENTER_CRITICAL();
        RTOS_OverrunCount += n - 1U;
        taskEXIT_CRITICAL();
    }
}

static void stimulus_task(void *arg)
{
    (void)arg;
    irq_enable(226U + PIT_CH_BASE, 5U);     /* the highest task: all exist */
    pit_start(PIT_CH_BASE, 1000U * STM_PER_US);
    for (;;) {
        base_wait();
        stimulus_step();
    }
}

static void measurement_task(void *arg)
{
    (void)arg;
    for (;;) {
        base_wait();
        measurements_step();
    }
}

/* 10 ms models: Butterworth filter, PID, observer */
static void fast_model_task(void *arg)
{
    static butter_t butter;
    static pid_state_t pid;
    static observer_t obs;
    TickType_t wake = xTaskGetTickCount();

    (void)arg;
    for (;;) {
        if (RTOS_FastEnable != 0U) {
            MODEL_Butterworth_V = butter_step(&butter, ADC_Potentiometer_V);
            MODEL_Pid = pid_step(&pid, ADC_ExpectedVoltage_V[0] - ADC_Average_V[0],
                                 cal_f(RTOS_PidKp, -1000.0f, 1000.0f),
                                 cal_f(RTOS_PidKi, -1000.0f, 1000.0f),
                                 cal_f(RTOS_PidKd, -1000.0f, 1000.0f), 0.01f);
            MODEL_Observer_V = observer_step(&obs,
                                             PWM_CommandedDuty_pct[0] * 0.01f * ADC_Vio_V,
                                             ADC0_Voltage_V[0],
                                             cal_f(ADC_Tau_ms, 0.1f, 1000.0f) * 0.001f, 0.01f);
        }
        task_wait(&wake, 10U);
    }
}

/* 100 ms models: RMS of the sine, spectrum of an ADC input, matrices */
static void slow_model_task(void *arg)
{
    static rms_t rms;
    static dft_t dft;
    TickType_t wake = xTaskGetTickCount();

    (void)arg;
    for (;;) {
        if (RTOS_SlowEnable != 0U) {
            float amp;
            uint32_t bin;

            MODEL_Rms = rms_step(&rms, Wave_Sine_Value);
            dft_put(&dft, ADC0_Voltage_V[0]);
            bin = dft_peak(&dft, &amp);
            MODEL_SpectrumPeak_Hz = (float)bin * (10.0f / (float)DFT_N);
            MODEL_SpectrumAmplitude_V = amp;
            MODEL_MatrixTrace = matrix_step(cal_u(RTOS_MatrixRepeat, 0U, 1000U));
        }
        task_wait(&wake, 100U);
    }
}

/* Is there something to show for an LED source? */
static uint32_t led_source(uint32_t source, uint32_t manual)
{
    static uint32_t seen[3];
    static uint32_t until[3];
    uint32_t count[3];
    uint32_t i;
    uint32_t act = 0U;

    count[0] = can_stat[0].rx;
    count[1] = can_stat[1].rx;
    count[2] = uart_stat[0].rx;
    for (i = 0U; i < 3U; i++) {
        if (count[i] != seen[i]) {
            seen[i] = count[i];
            until[i] = stim_ms + 50U;
        }
        if ((int32_t)(until[i] - stim_ms) > 0) {
            act |= 1UL << i;
        }
    }
    switch (source) {
    case 1U:
        return ((HIL_TestFailedCount != 0U) || (stim_tripped != 0U)) ? 1U : 0U;
    case 2U:
        return ((HIL_State == (uint8_t)ST_PASSED) ||
                ((HIL_State == (uint8_t)ST_RUNNING) && (HIL_TestFailedCount == 0U) &&
                 ((stim_ms & 0x80U) != 0U))) ? 1U : 0U;
    case 3U:
        return (act != 0U) ? 1U : 0U;
    case 4U:
        return act & 1U;
    case 5U:
        return (act >> 1) & 1U;
    case 6U:
        return xcp_is_connected();
    case 7U:
        return (act >> 2) & 1U;
    case 8U:
        return ((uint32_t)Heartbeat >> 2) & 1U;
    case 9U:
        return (Wave_Sine_Value > 0.0f) ? 1U : 0U;
    case 10U:
        return (Wave_Square_Value > 0.0f) ? 1U : 0U;
    case 11U:
        return (Wave_Saw_Value > 0.0f) ? 1U : 0U;
    case 12U:
        return (ADC_Potentiometer_V > (0.5f * ADC_Vref_V[1])) ? 1U : 0U;
    default:
        return (manual != 0U) ? 1U : 0U;
    }
}

static void led_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();

    (void)arg;
    for (;;) {
        uint32_t r = led_source(LED_Red_Source, LED_Red_Manual);
        uint32_t g = led_source(LED_Green_Source, LED_Green_Manual);
        uint32_t b = led_source(LED_Blue_Source, LED_Blue_Manual);
        uint32_t on = (LED_RGB_Enable != 0U) ? 1U : 0U;

        r = ((on != 0U) && (LED_Red_Enable != 0U)) ? r : 0U;
        g = ((on != 0U) && (LED_Green_Enable != 0U)) ? g : 0U;
        b = ((on != 0U) && (LED_Blue_Enable != 0U)) ? b : 0U;
        pad_write(PAD_LED_RED, r ^ 1U);         /* active low */
        pad_write(PAD_LED_GREEN, g ^ 1U);
        pad_write(PAD_LED_BLUE, b ^ 1U);
        LED_RGB_ActualMask = (uint8_t)(r | (g << 1) | (b << 2));
        task_wait(&wake, 10U);
    }
}

/* The 32-bit counters of the drivers, widened */
static void widen(v_u64 *to, uint32_t now, uint32_t *seen)
{
    uint32_t d = now - *seen;

    *seen = now;
    taskENTER_CRITICAL();
    *to += d;
    taskEXIT_CRITICAL();
}

static void diagnostics_task(void *arg)
{
    static uint32_t seen[4];
    TickType_t wake = xTaskGetTickCount();
    uint32_t i;

    (void)arg;
    for (;;) {
        widen(&CAN0_TxCount, can_stat[0].tx, &seen[0]);
        widen(&CAN0_RxCount, can_stat[0].rx, &seen[1]);
        widen(&CAN1_TxCount, can_stat[1].tx, &seen[2]);
        widen(&CAN1_RxCount, can_stat[1].rx, &seen[3]);
        for (i = 0U; i < CAN_BUSES; i++) {
            CAN_BusOffCount[i] = can_stat[i].bus_off;
            CAN_ErrorCount[i] = can_stat[i].errors;
            CAN_DroppedCount[i] = can_stat[i].dropped;
            CAN_LostCount[i] = can_stat[i].lost;
            UART_OverflowCount[i] = uart_stat[i].overflow;
        }
        for (i = 0U; i < PWM_SUBS; i++) {
            PWM_FaultCount[i] = pwm_fault.count[i];
        }
        task_wait(&wake, 100U);
    }
}

static void statistics_task(void *arg);

/* name, function, stack in words, priority. Order of RTOS_StackFree_pct. */
#define TASKS(X) \
    X("HIL_Stimulus",    stimulus_task,     512U, 6U) \
    X("HIL_Measurement", measurement_task,  512U, 5U) \
    X("XCP",             xcp_task,          512U, 5U) \
    X("CAN_Rx",          can_rx_task,       384U, 5U) \
    X("CAN_Tx",          can_tx_task,       512U, 4U) \
    X("HIL_FastModel",   fast_model_task,   384U, 4U) \
    X("UART",            uart_task,         512U, 3U) \
    X("HIL_SlowModel",   slow_model_task,   384U, 3U) \
    X("HIL_TestManager", hil_manager_task, 1024U, 3U) \
    X("LED",             led_task,          384U, 2U) \
    X("Diagnostics",     diagnostics_task,  384U, 2U) \
    X("Statistics",      statistics_task,   384U, 1U)

#define STACK(name, fn, words, priority) \
    static StackType_t stack_##fn[words] __attribute__ ((aligned(16)));
#define ENTRY(name, fn, words, priority) { name, fn, stack_##fn, words, priority },

TASKS(STACK)
static StaticTask_t tcb[12];
static const struct {
    const char *name;
    TaskFunction_t fn;
    StackType_t *stack;
    uint16_t words;
    uint8_t priority;
} tasks[12] = { TASKS(ENTRY) };

static void statistics_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    uint32_t idle = 0U;
    uint32_t then = stm_now();
    uint32_t irqs = ulPortTickInterrupts;

    (void)arg;
    for (;;) {
        uint32_t i;
        uint32_t now;
        uint32_t idle_now;

        for (i = 0U; i < 12U; i++) {
            RTOS_StackFree_pct[i] =
                (100U * (uint32_t)uxTaskGetStackHighWaterMark(handle[i])) / tasks[i].words;
        }
        task_wait(&wake, 1000U);
        now = stm_now();
        idle_now = (uint32_t)ulTaskGetIdleRunTimeCounter();
        RTOS_CPU_Load_pct = 100.0f * (1.0f - ((float)(idle_now - idle) / (float)(now - then)));
        RTOS_TickIrqRate_Hz = ulPortTickInterrupts - irqs;
        RTOS_TicksSuppressed = ulPortTicksSuppressed;
        irqs += RTOS_TickIrqRate_Hz;
        idle = idle_now;
        then = now;
    }
}

/* Outputs off, red LED, stop */
static void fatal(void)
{
    taskDISABLE_INTERRUPTS();
    flexpwm_output(0U);
    pad_write(PAD_LED_RED, 0U);
    for (;;) {
    }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    fatal();
}

static void clocks_gate(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000UL;
    MC_ME.RUN_PC[1].R = 0x000000FEUL;       /* on in every run mode */
    MC_ME.PCTL30.B.RUN_CFG = 1U;            /* PIT_0 */
    MC_ME.PCTL78.B.RUN_CFG = 1U;            /* FlexCAN_1 */
    MC_ME.PCTL79.B.RUN_CFG = 1U;            /* FlexCAN_0 */
    MC_ME.PCTL91.B.RUN_CFG = 1U;            /* LINFlexD_1 */
    MC_ME.PCTL104.B.RUN_CFG = 1U;           /* SENT_0 */
    MC_ME.PCTL126.B.RUN_CFG = 1U;           /* ADC_1 */
    MC_ME.PCTL204.B.RUN_CFG = 1U;           /* LINFlexD_0 */
    MC_ME.PCTL214.B.RUN_CFG = 1U;           /* SENT_1 */
    MC_ME.PCTL237.B.RUN_CFG = 1U;           /* ADC_0 */
    MC_ME.PCTL247.B.RUN_CFG = 1U;           /* eTimer_0 */
    MC_ME.PCTL251.B.RUN_CFG = 1U;           /* CTU_0 */
    MC_ME.PCTL255.B.RUN_CFG = 1U;           /* FlexPWM_0 */
}

static void clocks_init(void)
{
    MC_CGM.AC0_SC.R = 0x02000000UL;         /* PLL0 */
    MC_CGM.AC0_DC0.R = 0x80000000UL;        /* MOTC_CLK: 160 MHz */
    MC_CGM.AC0_DC2.R = 0x80040000UL;        /* ADC_CLK: 32 MHz */
    MC_CGM.AC1_DC1.R = 0x80010000UL;        /* SENT: 80 MHz */
}

/* The system clock, from the registers: PLL0 on the 40 MHz crystal */
static uint32_t core_clock(void)
{
    if ((MC_ME.GS.B.S_SYSCLK != 2U) || (PLLDIG.PLL0SR.B.LOCK == 0U)) {
        return 0U;
    }
    return (40000000UL / PLLDIG.PLL0DV.B.PREDIV) * PLLDIG.PLL0DV.B.MFD /
           PLLDIG.PLL0DV.B.RFDPHI;
}

__attribute__ ((section(".text")))
int main(void)
{
    uint32_t i;

    SetIVPR((unsigned int)&VTABLE);
    InitINTC();
    clocks_gate();
    system160mhz();
    clocks_init();
    time_init();

    pad_output(PAD_LED_RED, 1U);
    pad_output(PAD_LED_GREEN, 1U);
    pad_output(PAD_LED_BLUE, 1U);
    SYS_CoreClock_Hz = core_clock();
    if (SYS_CoreClock_Hz != configCPU_CLOCK_HZ) {
        fatal();
    }
    pad_input(PAD_SW1, 0U);                 /* pulled down on the board */
    pad_input(PAD_SW2, 0U);
    pad_input(PAD_HIL_ENABLE, 2U);
    pad_analog_input(PAD_GND_SENSE);

    flexpwm_init();                         /* masked: all outputs low */
    etimer_init();
    gpio_init();
    adc_init(ADC_SampleClocks);
    measurements_init();
    flexpwm_output(PWM_ALL);

    if ((comms_init() != 0) || (xcp_port_init() != 0)) {
        fatal();
    }
    for (i = 0U; i < 12U; i++) {
        handle[i] = xTaskCreateStatic(tasks[i].fn, tasks[i].name, tasks[i].words, NULL,
                                      (UBaseType_t)tasks[i].priority, tasks[i].stack,
                                      &tcb[i]);
    }
    vTaskStartScheduler();
    fatal();
    return 0;
}
