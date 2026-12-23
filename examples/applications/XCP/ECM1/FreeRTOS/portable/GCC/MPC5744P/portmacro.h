/*
 * FreeRTOS port for the MPC5744P (e200z4251n3 core, VLE only), for GCC and
 * clang.
 *
 * How the port works:
 *  - Every external interrupt (IVOR4) saves the whole task context on the
 *    task's stack and runs its C handler on the start-up stack, with
 *    interrupts disabled (handlers do not nest).
 *  - A context switch is only made on the way out of an interrupt. A task
 *    yields by setting INTC software interrupt 0, the tick is PIT_0 channel 0.
 *  - Critical sections clear MSR[EE]. A yield requested inside a critical
 *    section is taken when the section ends.
 *
 * The core has no SPE and no floating point registers (its single precision
 * instructions work on the GPRs), so the GPRs are the whole context. SPEFSCR
 * (floating point status and rounding mode) is not saved per task.
 */
#ifndef PORTMACRO_H
#define PORTMACRO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Type definitions */
#define portCHAR          char
#define portFLOAT         float
#define portDOUBLE        double
#define portLONG          long
#define portSHORT         short
#define portSTACK_TYPE    uint32_t
#define portBASE_TYPE     long

typedef portSTACK_TYPE   StackType_t;
typedef long             BaseType_t;
typedef unsigned long    UBaseType_t;

typedef uint32_t         TickType_t;
#define portMAX_DELAY              ( ( TickType_t ) 0xFFFFFFFFUL )
#define portTICK_TYPE_IS_ATOMIC    1

/* Architecture */
#define portSTACK_GROWTH      ( -1 )
#define portTICK_PERIOD_MS    ( ( TickType_t ) 1000 / configTICK_RATE_HZ )
#define portBYTE_ALIGNMENT    8
#define portNOP()             __asm__ volatile ( "se_nop" )

/* Yield */
extern volatile uint32_t ulPortYieldRequired;
void vPortYield( void );

#define portYIELD()                   vPortYield()
#define portEND_SWITCHING_ISR( x )    do { if( ( x ) != pdFALSE ) { ulPortYieldRequired = 1UL; } } while( 0 )
#define portYIELD_FROM_ISR( x )       portEND_SWITCHING_ISR( x )

/* Critical sections */
void vPortEnterCritical( void );
void vPortExitCritical( void );
uint32_t ulPortSetInterruptMask( void );
void vPortClearInterruptMask( uint32_t ulState );

#define portDISABLE_INTERRUPTS()                  __asm__ volatile ( "wrteei 0" )
#define portENABLE_INTERRUPTS()                   __asm__ volatile ( "wrteei 1" )
#define portENTER_CRITICAL()                      vPortEnterCritical()
#define portEXIT_CRITICAL()                       vPortExitCritical()
#define portSET_INTERRUPT_MASK_FROM_ISR()         ulPortSetInterruptMask()
#define portCLEAR_INTERRUPT_MASK_FROM_ISR( x )    vPortClearInterruptMask( x )

/* Task function macros */
#define portTASK_FUNCTION_PROTO( vFunction, pvParameters )    void vFunction( void * pvParameters )
#define portTASK_FUNCTION( vFunction, pvParameters )          void vFunction( void * pvParameters )

/* Interrupt handlers for the INTC vector table (software vector mode) */
void vPortYieldISR( void );   /* vector 0: software interrupt 0 */
void vPortTickISR( void );    /* vector 226: PIT_0 channel 0 */

/* Tickless idle (configUSE_TICKLESS_IDLE 1): PIT_0 channel 0 is stretched
 * over the idle time and the core waits */
void vPortSuppressTicksAndSleep( TickType_t xExpectedIdleTime );
#define portSUPPRESS_TICKS_AND_SLEEP( xExpectedIdleTime )    vPortSuppressTicksAndSleep( xExpectedIdleTime )

#ifdef __cplusplus
}
#endif

#endif /* PORTMACRO_H */
