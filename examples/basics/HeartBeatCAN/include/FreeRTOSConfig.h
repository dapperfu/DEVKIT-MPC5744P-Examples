/*
 * @file FreeRTOSConfig.h
 * @brief FreeRTOS V11.2.0 configuration for a fully tickless HeartBeatCAN.
 *
 * The tick rate is the logical time unit. It does not program a periodic
 * interrupt. Time comes from STM_0 channel 0 (vector 36). PIT channel 0
 * is left off. Spec section 5. Verifies: HBC-T010, HBC-T011, HBC-T016.
 *
 * configUSE_16_BIT_TICKS is the V11.2.0 switch. Defining it as 0 selects
 * a 32-bit tick. The kernel rejects defining both that macro and
 * configTICK_TYPE_WIDTH_IN_BITS.
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#define configCPU_CLOCK_HZ                       160000000UL
#define configPIT_CLOCK_HZ                       40000000UL
#define configTICK_RATE_HZ                       1000U

#define configUSE_PREEMPTION                     1
#define configUSE_TIME_SLICING                   0
#define configUSE_PORT_OPTIMISED_TASK_SELECTION  0
#define configUSE_TICKLESS_IDLE                  2
#define configEXPECTED_IDLE_TIME_BEFORE_SLEEP    2
#define configUSE_16_BIT_TICKS                   0
#define configMAX_PRIORITIES                     5
#define configMINIMAL_STACK_SIZE                 128
#define configMAX_TASK_NAME_LEN                  12
#define configIDLE_SHOULD_YIELD                  1
#define configUSE_TASK_NOTIFICATIONS             1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES    1
#define configUSE_MUTEXES                        0
#define configUSE_RECURSIVE_MUTEXES              0
#define configUSE_COUNTING_SEMAPHORES            0
#define configQUEUE_REGISTRY_SIZE                0
#define configENABLE_BACKWARD_COMPATIBILITY      0

/* No heap. The idle task memory is provided by main.c. HBC-T010. */
#define configSUPPORT_STATIC_ALLOCATION          1
#define configSUPPORT_DYNAMIC_ALLOCATION         0
#define configTOTAL_HEAP_SIZE                    0
#define configKERNEL_PROVIDED_STATIC_MEMORY      0

#define configUSE_IDLE_HOOK                      0
#define configUSE_TICK_HOOK                      0
#define configUSE_MALLOC_FAILED_HOOK             0
#define configCHECK_FOR_STACK_OVERFLOW           2

#define configUSE_TIMERS                         0
#define configUSE_CO_ROUTINES                    0
#define configUSE_TRACE_FACILITY                 0
#define configGENERATE_RUN_TIME_STATS            0

#define INCLUDE_vTaskDelay                       1
#define INCLUDE_xTaskDelayUntil                  1
#define INCLUDE_vTaskSuspend                     1
#define INCLUDE_vTaskDelete                      0
#define INCLUDE_vTaskPrioritySet                 0
#define INCLUDE_uxTaskPriorityGet                0
#define INCLUDE_xTaskGetSchedulerState           1
#define INCLUDE_uxTaskGetStackHighWaterMark      1
#define INCLUDE_xTaskGetIdleTaskHandle           0
#define INCLUDE_xTaskAbortDelay                  0

/*
 * Idle stops the core with a wait instruction. It does not step the tick.
 * The STM compare interrupt has already done that, including while a task
 * was running. The prototype uses unsigned long because this file is
 * included before TickType_t exists.
 */
void freertos_tickless_suppress(unsigned long expected_idle_time);
#define portSUPPRESS_TICKS_AND_SLEEP(x) \
    freertos_tickless_suppress((unsigned long)(x))

#define configASSERT(x) \
    do { \
        if ((x) == 0) { \
            __asm__ volatile ("wrteei 0"); \
            for (;;) { \
            } \
        } \
    } while (0)

#endif /* FREERTOS_CONFIG_H */
