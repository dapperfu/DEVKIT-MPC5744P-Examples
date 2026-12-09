/*
 * FreeRTOSConfig.h - TickBench. Found before ../Hello_World_FreeRTOS's.
 *
 * The tick rate and tickless idle come from the variant (bench.h). Static
 * allocation only, as in Heartbeat.
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include "bench.h"

#define configCPU_CLOCK_HZ                       160000000UL
#define configPIT_CLOCK_HZ                       BENCH_PIT_HZ
#define configTICK_RATE_HZ                       BENCH_TICK_HZ
#define configUSE_PREEMPTION                     1
#define configUSE_TIME_SLICING                   1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION  0
#define configMAX_PRIORITIES                     8
#define configMINIMAL_STACK_SIZE                 BENCH_IDLE_STACK_WORDS
#define configMAX_TASK_NAME_LEN                  8
#define configTICK_TYPE_WIDTH_IN_BITS            TICK_TYPE_WIDTH_32_BITS
#define configIDLE_SHOULD_YIELD                  1
#define configUSE_TASK_NOTIFICATIONS             1
#define configUSE_MUTEXES                        0
#define configUSE_RECURSIVE_MUTEXES              0
#define configUSE_COUNTING_SEMAPHORES            0
#define configQUEUE_REGISTRY_SIZE                0
#define configENABLE_BACKWARD_COMPATIBILITY      0

#define configSUPPORT_STATIC_ALLOCATION          1
#define configSUPPORT_DYNAMIC_ALLOCATION         0
#define configTOTAL_HEAP_SIZE                    0
#define configKERNEL_PROVIDED_STATIC_MEMORY      0

#define configUSE_IDLE_HOOK                      1
#define configUSE_TICK_HOOK                      0
#define configUSE_MALLOC_FAILED_HOOK             0
#define configCHECK_FOR_STACK_OVERFLOW           2
#define configUSE_TIMERS                         0
#define configUSE_CO_ROUTINES                    0
#define configUSE_TRACE_FACILITY                 0
#define configGENERATE_RUN_TIME_STATS            0

/* Tickless idle: the application's own sleep (bench_idle.c), which stops
 * PIT_0 channel 0 and puts the core in wait */
#if BENCH_IDLE_SLEEP
#define configUSE_TICKLESS_IDLE                  2
#define configEXPECTED_IDLE_TIME_BEFORE_SLEEP    2
#ifndef __ASSEMBLER__
extern void bench_suppress_ticks_and_sleep(uint32_t expected_idle_ticks);
#endif
#define portSUPPRESS_TICKS_AND_SLEEP( x )        bench_suppress_ticks_and_sleep( x )
#else
#define configUSE_TICKLESS_IDLE                  0
#endif

#define INCLUDE_vTaskDelay                       0
#define INCLUDE_xTaskDelayUntil                  1
#define INCLUDE_vTaskSuspend                     1   /* portMAX_DELAY blocks for ever */
#define INCLUDE_vTaskDelete                      0
#define INCLUDE_vTaskPrioritySet                 0
#define INCLUDE_uxTaskPriorityGet                0
#define INCLUDE_xTaskGetSchedulerState           0
#define INCLUDE_uxTaskGetStackHighWaterMark      0
#define INCLUDE_xTaskGetIdleTaskHandle           0

#define configASSERT( x )    do { if( !( x ) ) { __asm__ volatile ( "wrteei 0" ); for( ; ; ) { } } } while( 0 )

#endif /* FREERTOS_CONFIG_H */
