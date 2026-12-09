/*
 * main.c - clocks, extinguished LEDs, eight static tasks, scheduler.
 *
 * Startup has already initialised SRAM and disabled SWT0. The FCCU stays
 * at reset. The checker core is not started.
 *
 * Implements: HB-SYS-003, HB-SYS-004, HB-LED-004, HB-MEM-002, HB-RTOS-002
 */
#include "FreeRTOS.h"
#include "task.h"

#include "derivative.h"
#include "project.h"
#include "mode_entry.h"
#include "heartbeats.h"

/* Implements: HB-CAN-001. FlexCAN_0 comes up before any task runs. */

#define LED_RED_PIN      PC11
#define LED_GREEN_PIN    PC12
#define LED_BLUE_PIN     PC13
#define PROBE_RED_PIN    PA0
#define PROBE_GREEN_PIN  PA1
#define PROBE_BLUE_PIN   PA2
#define LED_OFF          1U

extern void SetIVPR(unsigned int x);
extern void InitINTC(void);
extern void VTABLE(void);

static StackType_t heartbeat_u32_stack[HEARTBEAT_U32_STACK_DEPTH];
static StaticTask_t heartbeat_u32_tcb;
static StackType_t heartbeat_u16_stack[HEARTBEAT_U16_STACK_DEPTH];
static StaticTask_t heartbeat_u16_tcb;
static StackType_t heartbeat_u8_inc_stack[HEARTBEAT_U8_INC_STACK_DEPTH];
static StaticTask_t heartbeat_u8_inc_tcb;
static StackType_t heartbeat_u8_dec_stack[HEARTBEAT_U8_DEC_STACK_DEPTH];
static StaticTask_t heartbeat_u8_dec_tcb;
static StackType_t heartbeat_led_red_stack[HEARTBEAT_LED_RED_STACK_DEPTH];
static StaticTask_t heartbeat_led_red_tcb;
static StackType_t heartbeat_led_green_stack[HEARTBEAT_LED_GREEN_STACK_DEPTH];
static StaticTask_t heartbeat_led_green_tcb;
static StackType_t heartbeat_led_blue_stack[HEARTBEAT_LED_BLUE_STACK_DEPTH];
static StaticTask_t heartbeat_led_blue_tcb;
static StackType_t heartbeat_can_tx_stack[HEARTBEAT_CAN_TX_STACK_DEPTH];
static StaticTask_t heartbeat_can_tx_tcb;

static StaticTask_t heartbeat_idle_tcb;
static StackType_t heartbeat_idle_stack[HEARTBEAT_IDLE_STACK_DEPTH];
static TaskHandle_t heartbeat_task_handles[HB_TASK_COUNT];

static void led_pins_off(void)
{
    SIUL2.GPDO[LED_RED_PIN].R = LED_OFF;
    SIUL2.GPDO[LED_GREEN_PIN].R = LED_OFF;
    SIUL2.GPDO[LED_BLUE_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_RED_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_GREEN_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_BLUE_PIN].R = LED_OFF;

    SIUL2.MSCR[LED_RED_PIN].B.OBE = 1;
    SIUL2.MSCR[LED_GREEN_PIN].B.OBE = 1;
    SIUL2.MSCR[LED_BLUE_PIN].B.OBE = 1;
    SIUL2.MSCR[PROBE_RED_PIN].B.OBE = 1;
    SIUL2.MSCR[PROBE_GREEN_PIN].B.OBE = 1;
    SIUL2.MSCR[PROBE_BLUE_PIN].B.OBE = 1;
}

static void peri_clock_gating(void)
{
    MC_ME.RUN_PC[0].R = 0x00000000U;
    MC_ME.RUN_PC[1].R = 0x000000FEU;
    MC_ME.PCTL30.B.RUN_CFG = 0x1;   /* PIT_0: FreeRTOS tick */
    MC_ME.PCTL79.B.RUN_CFG = 0x1;   /* FlexCAN_0 */
}

static void create_task(TaskFunction_t fn,
                         const char *name,
                         uint32_t depth,
                         UBaseType_t priority,
                         StackType_t *stack,
                         StaticTask_t *tcb,
                         heartbeat_task_id_t id)
{
    TaskHandle_t handle;

    handle = xTaskCreateStatic(fn, name, depth, NULL, priority, stack, tcb);
    configASSERT(handle != NULL);
    heartbeat_task_handles[id] = handle;
}

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb,
                                   StackType_t **stack,
                                   configSTACK_DEPTH_TYPE *depth)
{
    *tcb = &heartbeat_idle_tcb;
    *stack = heartbeat_idle_stack;
    *depth = (configSTACK_DEPTH_TYPE)HEARTBEAT_IDLE_STACK_DEPTH;
}

void vApplicationIdleHook(void)
{
    heartbeat_task_id_t id;

    heartbeat_timebase_start();
    heartbeat_diag.tick = (uint32_t)xTaskGetTickCount();
    heartbeat_diag.idle_stack_free_words =
        (uint32_t)uxTaskGetStackHighWaterMark(NULL);
    for (id = HB_TASK_U32; id < HB_TASK_COUNT; id++) {
        if (heartbeat_task_handles[id] != NULL) {
            heartbeat_diag.task[id].stack_free_words =
                (uint32_t)uxTaskGetStackHighWaterMark(heartbeat_task_handles[id]);
        }
    }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    heartbeat_diag.stack_overflow = 1U;
    taskDISABLE_INTERRUPTS();
    SIUL2.GPDO[LED_GREEN_PIN].R = LED_OFF;
    SIUL2.GPDO[LED_BLUE_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_GREEN_PIN].R = LED_OFF;
    SIUL2.GPDO[PROBE_BLUE_PIN].R = LED_OFF;
    SIUL2.GPDO[LED_RED_PIN].R = 0U;
    SIUL2.GPDO[PROBE_RED_PIN].R = 0U;
    for (;;) {
    }
}

__attribute__((section(".text")))
int main(void)
{
    SetIVPR((unsigned int)&VTABLE);
    InitINTC();

    peri_clock_gating();
    system160mhz();
    led_pins_off();
    heartbeat_can_init();

    create_task(CanTxTask, "CAN_TX", HEARTBEAT_CAN_TX_STACK_DEPTH,
                HEARTBEAT_PRIO_CAN_TX, heartbeat_can_tx_stack, &heartbeat_can_tx_tcb,
                HB_TASK_CAN_TX);
    create_task(HeartbeatU32Task, "HB_U32", HEARTBEAT_U32_STACK_DEPTH,
                HEARTBEAT_PRIO_U32, heartbeat_u32_stack, &heartbeat_u32_tcb,
                HB_TASK_U32);
    create_task(HeartbeatU16Task, "HB_U16", HEARTBEAT_U16_STACK_DEPTH,
                HEARTBEAT_PRIO_U16, heartbeat_u16_stack, &heartbeat_u16_tcb,
                HB_TASK_U16);
    create_task(LedBlueTask, "LED_B", HEARTBEAT_LED_BLUE_STACK_DEPTH,
                HEARTBEAT_PRIO_LED, heartbeat_led_blue_stack, &heartbeat_led_blue_tcb,
                HB_TASK_LED_BLUE);
    create_task(LedGreenTask, "LED_G", HEARTBEAT_LED_GREEN_STACK_DEPTH,
                HEARTBEAT_PRIO_LED, heartbeat_led_green_stack, &heartbeat_led_green_tcb,
                HB_TASK_LED_GREEN);
    create_task(LedRedTask, "LED_R", HEARTBEAT_LED_RED_STACK_DEPTH,
                HEARTBEAT_PRIO_LED, heartbeat_led_red_stack, &heartbeat_led_red_tcb,
                HB_TASK_LED_RED);
    create_task(HeartbeatU8IncTask, "HB_U8I", HEARTBEAT_U8_INC_STACK_DEPTH,
                HEARTBEAT_PRIO_U8, heartbeat_u8_inc_stack, &heartbeat_u8_inc_tcb,
                HB_TASK_U8_INC);
    create_task(HeartbeatU8DecTask, "HB_U8D", HEARTBEAT_U8_DEC_STACK_DEPTH,
                HEARTBEAT_PRIO_U8, heartbeat_u8_dec_stack, &heartbeat_u8_dec_tcb,
                HB_TASK_U8_DEC);

    vTaskStartScheduler();
    vApplicationStackOverflowHook(NULL, NULL);
    return 0;
}
