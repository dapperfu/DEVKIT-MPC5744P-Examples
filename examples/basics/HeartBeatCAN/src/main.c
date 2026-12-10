/*
 * @file main.c
 * @brief HeartBeatCAN: four CAN heartbeats, a breathing LED, no kernel tick.
 *
 * No ASIL was assigned. The structure follows the ASIL D methods in the
 * project rules (one exit path per function, no dynamic memory, no
 * recursion). That is not an ISO 26262 compliance claim, and FreeRTOS
 * V11.2.0 is unqualified third-party software.
 *
 * Spec sections 4, 5, and 6.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "mode_entry.h"

#include "adc.h"
#include "board_config.h"
#include "diagnostics.h"
#include "etimer_pwm.h"
#include "flexcan.h"
#include "heartbeat.h"
#include "led_breathing.h"
#include "stm.h"

extern void SetIVPR(unsigned int vector_base);
extern void InitINTC(void);
extern void VTABLE(void);

static StaticTask_t idle_tcb;
static StackType_t idle_stack[HBC_STACK_IDLE];

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                   configSTACK_DEPTH_TYPE *stack_words)
{
    *tcb = &idle_tcb;
    *stack = idle_stack;
    *stack_words = (configSTACK_DEPTH_TYPE)HBC_STACK_IDLE;
}

static void peri_clock_gating(void)
{
    /*
     * Reference: MPC5744PRM Rev. 6, 59.3.25 MC_ME_RUN_PCn, p. 2348.
     * PCTL79 is CAN_0, PCTL126 is ADC_1, PCTL247 is eTimer_0.
     * PIT_0 is not gated on. HBC-T011.
     */
    MC_ME.RUN_PC[0].R = 0x00000000UL;
    MC_ME.RUN_PC[1].R = 0x000000FEUL;
    MC_ME.PCTL79.B.RUN_CFG = 1U;
    MC_ME.PCTL126.B.RUN_CFG = 1U;
    MC_ME.PCTL247.B.RUN_CFG = 1U;
}

static void clock_outputs(void)
{
    /*
     * Reference: MPC5744PRM Rev. 6, MC_CGM auxiliary clock 0.
     * system160mhz() does not program MOTC or the ADC clock.
     * SELCTL = PLL0. DC0 divide 1 is 160 MHz MOTC. DC2 divide 5 is
     * the ADC clock at 32 MHz.
     */
    MC_CGM.AC0_SC.R = 0x02000000UL;
    MC_CGM.AC0_DC0.R = 0x80000000UL;
    MC_CGM.AC0_DC2.R = 0x80040000UL;
}

static void leds_off(void)
{
    SIUL2.MSCR[BOARD_PAD_RED].B.SSS = 0U;
    SIUL2.MSCR[BOARD_PAD_RED].B.OBE = 1U;
    SIUL2.GPDO[BOARD_PAD_RED].R = (uint8_t)BOARD_LED_OFF;
    SIUL2.MSCR[BOARD_PAD_BLUE].B.SSS = 0U;
    SIUL2.MSCR[BOARD_PAD_BLUE].B.OBE = 1U;
    SIUL2.GPDO[BOARD_PAD_BLUE].R = (uint8_t)BOARD_LED_OFF;
}

static void fatal(void)
{
    taskDISABLE_INTERRUPTS();
    SIUL2.GPDO[BOARD_PAD_RED].R = (uint8_t)BOARD_LED_ON;
    for (;;) {
    }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    fatal();
}

int main(void)
{
    SetIVPR((unsigned int)&VTABLE);
    InitINTC();
    peri_clock_gating();
    system160mhz();
    clock_outputs();
    leds_off();
    etimer_pwm_init();
    adc_init();
    flexcan_init();
    stm_start();
    diag_init(stm_now());
    heartbeat_create_task();
    led_create_tasks();
    vTaskStartScheduler();
    fatal();
    return 0;
}
