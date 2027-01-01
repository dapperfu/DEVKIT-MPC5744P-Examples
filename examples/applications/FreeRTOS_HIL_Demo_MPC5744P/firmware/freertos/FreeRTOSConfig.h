/*
 * FreeRTOS configuration for the FreeRTOS_HIL_Demo_MPC5744P example.
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* Clocks set up by system160mhz(), checked by main(): 160 MHz system clock,
 * PBRIDGE (the clock of STM and PIT) = system clock / 4. */
#define configCPU_CLOCK_HZ                       160000000UL
#define configSTM_CLOCK_HZ                       40000000UL
#define configTICK_RATE_HZ                       1000U

#define configUSE_PREEMPTION                     1
#define configUSE_TIME_SLICING                   1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION  0
#define configUSE_TICKLESS_IDLE                  1   /* port.c: vPortSuppressTicksAndSleep */
#define configEXPECTED_IDLE_TIME_BEFORE_SLEEP    2
#define configMAX_PRIORITIES                     7
#define configMINIMAL_STACK_SIZE                 256     /* words; a saved context is 40 */
#define configMAX_TASK_NAME_LEN                  16
#define configTICK_TYPE_WIDTH_IN_BITS            TICK_TYPE_WIDTH_32_BITS
#define configIDLE_SHOULD_YIELD                  1
#define configUSE_TASK_NOTIFICATIONS             1
#define configUSE_MUTEXES                        1
#define configUSE_RECURSIVE_MUTEXES              0
#define configUSE_COUNTING_SEMAPHORES            0
#define configQUEUE_REGISTRY_SIZE                0
#define configENABLE_BACKWARD_COMPATIBILITY      0

/* Memory: static only. There is no heap and no heap_x.c in the build. */
#define configSUPPORT_STATIC_ALLOCATION          1
#define configSUPPORT_DYNAMIC_ALLOCATION         0
#define configKERNEL_PROVIDED_STATIC_MEMORY      1   /* idle task */

/* Hooks */
#define configUSE_IDLE_HOOK                      0
#define configUSE_TICK_HOOK                      0
#define configUSE_MALLOC_FAILED_HOOK             0
#define configCHECK_FOR_STACK_OVERFLOW           2

/* Run time statistics from the STM; the rest is not used */
#define configUSE_TIMERS                         0
#define configUSE_CO_ROUTINES                    0
#define configUSE_TRACE_FACILITY                 0
#ifndef __ASSEMBLER__
#include <stdint.h>
extern uint32_t stm_now(void);                     /* pit.c */
extern void vPortSuppressTicksAndSleep(uint32_t ulExpected);
extern volatile uint32_t ulPortTickInterrupts, ulPortTicksSuppressed;
#endif
#define portSUPPRESS_TICKS_AND_SLEEP( x )        vPortSuppressTicksAndSleep( x )
#define configGENERATE_RUN_TIME_STATS            1
#define configRUN_TIME_COUNTER_TYPE              uint32_t
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS()          /* time_init() did */
#define portGET_RUN_TIME_COUNTER_VALUE()         stm_now()

/* API functions */
#define INCLUDE_vTaskDelay                       1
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
