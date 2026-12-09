/*
 * main.c - Heartbeat: four CAN heartbeat counters on FlexCAN_0 and the
 * three colours of the RGB LED, from eight statically allocated FreeRTOS
 * tasks. See README.md and docs/requirements.md.
 *
 *   Task                Period   Prio  Does
 *   CanTxTask           event    6     queue -> FlexCAN_0 mailboxes 0..3
 *   HeartbeatU32Task    10 ms    5     0x101, uint32_t, +1
 *   HeartbeatU16Task    100 ms   4     0x102, uint16_t, +1
 *   LedBlueTask         125 ms   3     PC13 toggle, 4 Hz
 *   LedGreenTask        250 ms   3     PC12 toggle, 2 Hz
 *   LedRedTask          500 ms   3     PC11 toggle, 1 Hz
 *   HeartbeatU8IncTask  1000 ms  2     0x104, uint8_t, +1
 *   HeartbeatU8DecTask  2000 ms  2     0x105, uint8_t, -1
 *   idle                -        0     idle hook, stack mark
 *
 * Implements: HB-SYS-001, HB-SYS-003, HB-SYS-004, HB-RTOS-006, HB-MEM-002,
 *             HB-MEM-006
 *
 * Test HW:   DEVKIT-MPC5744P Rev. E1 (BOARD_REV 'E'), 12 V for CAN
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"

#include "flexcan0.h"
#include "heartbeats.h"
#include "timing.h"

/* MPC57xx__Interrupt_Init.c */
extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

/* led_tasks.c */
extern void led_init(void);

/* Diagnostics, readable at its symbol by a debugger, QMP or the tests.
 * Implements: HB-TX-005, HB-TIM-002, HB-MEM-006 */
volatile hb_diag_t heartbeat_diag = { HB_DIAG_MAGIC, HB_DIAG_VERSION };

/* The idle task's memory, which the kernel asks for because
 * configSUPPORT_STATIC_ALLOCATION is 1. Implements: HB-MEM-002 */
static StaticTask_t idle_tcb;
static StackType_t idle_stack[IDLE_TASK_STACK_WORDS];

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                   configSTACK_DEPTH_TYPE *stack_words)
{
    *tcb = &idle_tcb;
    *stack = idle_stack;
    *stack_words = IDLE_TASK_STACK_WORDS;
}

/* Clocks of the peripherals in use, on in every run mode.
 * MPC5744PRM Rev. 6: 59.3.25 MC_ME_RUN_PCn, p. 2348; 59.3.30 MC_ME_PCTL30
 * (PIT_0), p. 2354; 59.3.35 MC_ME_PCTL79 (CAN_0), p. 2359. */
static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000UL;  /* configuration 0: clocks off */
    MC_ME.RUN_PC[1].R = 0x000000FEUL;  /* configuration 1: on in every RUN mode */

    MC_ME.PCTL30.B.RUN_CFG = 0x1U;     /* PIT_0: tick and time stamps */
    MC_ME.PCTL79.B.RUN_CFG = 0x1U;     /* CAN_0 */
}

void fatal(void)
{
    taskDISABLE_INTERRUPTS();
    SIUL2.GPDO[LED_GREEN_PAD].R = LED_LEVEL_OFF;
    SIUL2.GPDO[LED_BLUE_PAD].R = LED_LEVEL_OFF;
    SIUL2.GPDO[LED_RED_PAD].R = LED_LEVEL_ON;
    for (;;) {
        /* Stop with the red LED on */
    }
}

/* Implements: HB-RTOS-006 (method 2, configCHECK_FOR_STACK_OVERFLOW) */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    fatal();
}

/* Stack high-water marks: the handles to watch, and the idle hook that
 * measures them one at a time. Implements: HB-MEM-006 */
static TaskHandle_t watched[HB_STACK_COUNT];

void hb_stack_watch(uint32_t which, void *task_handle)
{
    configASSERT(which < HB_STACK_COUNT);
    watched[which] = (TaskHandle_t)task_handle;
}

static void stack_mark(uint32_t which, uint32_t free_words)
{
    if (which < (uint32_t)HB_TASK_COUNT) {
        heartbeat_diag.task[which].stack_free_min = free_words;
    } else if (which == HB_STACK_CAN_TX) {
        heartbeat_diag.can_tx_stack_free_min = free_words;
    } else {
        heartbeat_diag.idle_stack_free_min = free_words;
    }
}

/* Runs whenever nothing else can: count, and measure one stack. The mark
 * is the lowest free space a stack ever had (FreeRTOS fills stacks with
 * 0xA5 and scans for the first changed byte), so measuring in the idle
 * time loses nothing. Implements: HB-RTOS-006 */
void vApplicationIdleHook(void)
{
    static uint32_t next;
    TaskHandle_t task;

    heartbeat_diag.idle_hook_calls = heartbeat_diag.idle_hook_calls + 1U;

    if (watched[HB_STACK_IDLE] == NULL) {
        watched[HB_STACK_IDLE] = xTaskGetIdleTaskHandle();
    }
    task = watched[next];
    if (task != NULL) {
        stack_mark(next, (uint32_t)uxTaskGetStackHighWaterMark(task));
    }
    next = (next + 1U < HB_STACK_COUNT) ? (next + 1U) : 0U;
}

__attribute__ ((section(".text")))
int main(void)
{
    /* 1. Start-up (startup.S) has set up RAM, the stack and small data,
     *    turned off the SWT watchdogs, and runs this on core 0 only (the
     *    checker core of the lockstep pair is not a separate processor,
     *    HB-SYS-004). The FCCU keeps its reset configuration.
     * 2. Exception vectors and the INTC in software vector mode. Interrupts
     *    stay disabled until the scheduler starts the first task. */
    SetIVPR((unsigned int)&VTABLE);
    InitINTC();

    /* 3. Peripheral clocks, then 160 MHz from the PLL (the peripheral
     *    configuration takes effect with this mode transition) */
    peri_clock_gating();
    system160mhz();

    /* 4. RGB LED pads: outputs, all off */
    led_init();

    /* 5. FlexCAN_0, its pads, transceiver and interrupts */
    flexcan0_init();

    /* 6. Time stamp counter for the diagnostics */
    timing_init();

    /* 7. Static queue and semaphore, then the tasks */
    can_tx_create();
    heartbeat_create_tasks();
    led_create_tasks();

    /* 8. Run; does not return */
    vTaskStartScheduler();

    fatal();
    return 0;
}
