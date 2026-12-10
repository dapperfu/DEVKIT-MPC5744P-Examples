/*
 * main.c - TickBench: how a FreeRTOS kernel's way of keeping time affects
 * the timing of the same four periodic tasks. See README.md and bench.h.
 *
 * Every variant uses the unchanged FreeRTOS V11.2.0 kernel and MPC5744P
 * port of ../Hello_World_FreeRTOS. Static allocation only.
 *
 * Test HW:   DEVKIT-MPC5744P Rev. E1; in QEMU, the e200 fork's
 *            devkit-mpc5744p machine
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"

#include "bench.h"

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

static StaticTask_t idle_tcb;
static StackType_t idle_stack[BENCH_IDLE_STACK_WORDS];

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                   configSTACK_DEPTH_TYPE *stack_words)
{
    *tcb = &idle_tcb;
    *stack = idle_stack;
    *stack_words = BENCH_IDLE_STACK_WORDS;
}

void bench_fatal(void)
{
    taskDISABLE_INTERRUPTS();
    SIUL2.GPDO[BENCH_PAD_GREEN].R = BENCH_LED_OFF;
    SIUL2.GPDO[BENCH_PAD_BLUE].R = BENCH_LED_OFF;
    SIUL2.GPDO[BENCH_PAD_RED].R = 0U;
    for (;;) {
        /* Stop with the red LED on */
    }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    bench_fatal();
}

/* PIT_0 and ADC_1 clocks, on in every run mode. MPC5744PRM Rev. 6:
 * 59.3.25 MC_ME_RUN_PCn, p. 2348; 59.3.30 MC_ME_PCTLn, p. 2354. */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000UL;
    MC_ME.RUN_PC[1].R = 0x000000FEUL;
    MC_ME.PCTL30.B.RUN_CFG = 0x1U;     /* PIT_0 */
    MC_ME.PCTL126.B.RUN_CFG = 0x1U;    /* ADC_1: the potentiometer */
}

__attribute__ ((section(".text")))
int main(void)
{
    SetIVPR((unsigned int)&VTABLE);
    InitINTC();

    peri_clock_gating();
    system160mhz();

    bench_pads_init();
    bench_heart_init();
    bench_time_init();
    bench_create_tasks();
    bench_heart_create();

    vTaskStartScheduler();

    bench_fatal();
    return 0;
}
