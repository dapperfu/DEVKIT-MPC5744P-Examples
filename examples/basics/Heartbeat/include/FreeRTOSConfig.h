/*
 * FreeRTOS configuration for the Heartbeat example (FreeRTOS V11.2.0, the
 * kernel and MPC5744P port of examples/basics/Hello_World_FreeRTOS).
 *
 * Implements: HB-RTOS-001, HB-RTOS-006, HB-MEM-001
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* Clocks set up by system160mhz(): 160 MHz system clock, PBRIDGE (the PIT
 * clock) = system clock / 4. The port's tick is PIT_0 channel 0. */
#define configCPU_CLOCK_HZ                       160000000UL
#define configPIT_CLOCK_HZ                       40000000UL
#define configTICK_RATE_HZ                       1000U

#define configUSE_PREEMPTION                     1
#define configUSE_TIME_SLICING                   1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION  0
#define configUSE_TICKLESS_IDLE                  0
#define configMAX_PRIORITIES                     8
#define configMINIMAL_STACK_SIZE                 128     /* words; the idle task's stack */
#define configMAX_TASK_NAME_LEN                  12
#define configTICK_TYPE_WIDTH_IN_BITS            TICK_TYPE_WIDTH_32_BITS
#define configIDLE_SHOULD_YIELD                  1
#define configUSE_TASK_NOTIFICATIONS             1
#define configUSE_MUTEXES                        0
#define configUSE_RECURSIVE_MUTEXES              0
#define configUSE_COUNTING_SEMAPHORES            1       /* free transmit mailboxes */
#define configQUEUE_REGISTRY_SIZE                0
#define configENABLE_BACKWARD_COMPATIBILITY      0

/* Memory: everything static, no heap. Implements: HB-MEM-001
 * The kernel asks the application for the idle task's memory
 * (vApplicationGetIdleTaskMemory() in src/main.c). */
#define configSUPPORT_STATIC_ALLOCATION          1
#define configSUPPORT_DYNAMIC_ALLOCATION         0
#define configTOTAL_HEAP_SIZE                    0
#define configKERNEL_PROVIDED_STATIC_MEMORY      0

/* Hooks */
#define configUSE_IDLE_HOOK                      1
#define configUSE_TICK_HOOK                      0
#define configUSE_MALLOC_FAILED_HOOK             0       /* nothing can fail to allocate */
#define configCHECK_FOR_STACK_OVERFLOW           2

/* Software timers are off: no timer task, so no
 * vApplicationGetTimerTaskMemory(). */
#define configUSE_TIMERS                         0
#define configUSE_CO_ROUTINES                    0
#define configUSE_TRACE_FACILITY                 1
#define configGENERATE_RUN_TIME_STATS            0

/* API functions. FreeRTOS V11 names the periodic delay xTaskDelayUntil();
 * it returns pdFALSE when the deadline had already passed (HB-RTOS-005). */
#define INCLUDE_vTaskDelay                       0
#define INCLUDE_xTaskDelayUntil                  1
#define INCLUDE_vTaskSuspend                     1   /* portMAX_DELAY blocks for ever */
#define INCLUDE_vTaskDelete                      0
#define INCLUDE_vTaskPrioritySet                 0
#define INCLUDE_uxTaskPriorityGet                0
#define INCLUDE_xTaskGetSchedulerState           1
#define INCLUDE_uxTaskGetStackHighWaterMark      1
#define INCLUDE_xTaskGetIdleTaskHandle           1

/* Stop here, with interrupts disabled, when the kernel finds an error */
#define configASSERT( x )    do { if( !( x ) ) { __asm__ volatile ( "wrteei 0" ); for( ; ; ) { } } } while( 0 )

#endif /* FREERTOS_CONFIG_H */
