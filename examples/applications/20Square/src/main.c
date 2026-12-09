/*
 * main.c - 20Square: ten FlexPWM + ten GPIO square waves, one ELF.
 *
 * Implements: SQ-SYS-001, SQ-SYS-003, SQ-CTL-001, SQ-LED-003
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"

#include "sq_bench.h"
#include "sq_clock.h"
#include "sq_config.h"
#include "sq_flexpwm.h"
#include "sq_gpio.h"
#include "sq_heart.h"
#include "sq_stm.h"

extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

static StaticTask_t idle_tcb;
static StackType_t idle_stack[SQ_IDLE_STACK_WORDS];

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                   configSTACK_DEPTH_TYPE *stack_words)
{
    *tcb = &idle_tcb;
    *stack = idle_stack;
    *stack_words = SQ_IDLE_STACK_WORDS;
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

void vApplicationIdleHook(void)
{
}

static void start_gpio_mode(void)
{
    switch (sq_control.mode) {
    case SQ_MODE_B_PIT:
        sq_mode_b_start();
        break;
    case SQ_MODE_C_FREERTOS_ONE:
        sq_mode_c_start();
        break;
    case SQ_MODE_D_FREERTOS_TEN:
        sq_mode_d_start();
        break;
    case SQ_MODE_E_PARALLEL:
        sq_mode_e_start();
        break;
    default:
        break;
    }
}

__attribute__((section(".text")))
int main(void)
{
    uint32_t pll0dv = 0U;
    uint32_t ac0_dc0 = 0U;
    uint32_t motc = 0U;

    SetIVPR((unsigned int)&VTABLE);
    InitINTC();

    sq_control_init_defaults();
    sq_clock_init(&pll0dv, &ac0_dc0, &motc);
    sq_stats.pll0dv = pll0dv;
    sq_stats.ac0_dc0 = ac0_dc0;
    sq_stats.motc_hz = motc;

    sq_stm_init();
    sq_gpio_init();
    sq_heart_init();
    sq_flexpwm_init();
    sq_stats.flexpwm0_run = 1U;
    sq_stats.flexpwm1_run = 1U;

    if (sq_control.mode == SQ_MODE_A_BAREMETAL) {
        /* Interrupts stay off; FlexPWM already runs autonomously. The
         * loop polls the heartbeat timer. */
        sq_heart_poll_start();
        sq_mode_a_run();
    }

    start_gpio_mode();
    sq_heart_task_start();
    sq_load_start();
    vTaskStartScheduler();

    for (;;) {
    }
    return 0;
}
