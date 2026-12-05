/*
 * FreeRTOS port for the MPC5744P (e200z4251n3 core, VLE only).
 * See portmacro.h for how the port works; portasm.S has the interrupt entry.
 */
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

/* MSR[EE]: external interrupt enable */
#define portMSR_EE               0x00008000UL

/* INTC_SSCIR bits */
#define portSSCIR_SET            0x02U
#define portSSCIR_CLR            0x01U

/* INTC_PSR: send to processor 0, with a priority (1 is the lowest) */
#define portPSR_CPU0             0x8000U
#define portYIELD_VECTOR         0
#define portYIELD_PRIORITY       1U
#define portTICK_VECTOR          226
#define portTICK_PRIORITY        2U

/* Saved context, in 32-bit words from the stack pointer (see portasm.S) */
#define portCTX_WORDS            40
#define portCTX_BACKCHAIN        0
#define portCTX_SRR0             2
#define portCTX_SRR1             3
#define portCTX_LR               5
#define portCTX_R3               9

/* Not zero until the scheduler starts, so that critical sections used before
 * then leave interrupts disabled. */
static UBaseType_t uxCriticalNesting = 0xAAAAAAAAUL;

/* Set to switch context on the way out of the current interrupt. */
volatile uint32_t ulPortYieldRequired = 0UL;

/* portasm.S: load the context of pxCurrentTCB and return into that task. */
extern void vPortRestoreContext( void );

static uint32_t prvGetMSR( void )
{
    uint32_t ulMSR;

    __asm__ volatile ( "mfmsr %0" : "=r" ( ulMSR ) );
    return ulMSR;
}

static void prvTaskExitError( void )
{
    /* A task function must not return. */
    portDISABLE_INTERRUPTS();

    for( ; ; )
    {
    }
}

StackType_t * pxPortInitialiseStack( StackType_t * pxTopOfStack,
                                     TaskFunction_t pxCode,
                                     void * pvParameters )
{
    StackType_t * pxFrame;

    /* EABI: 8 byte stack alignment; 16 is used here. */
    pxTopOfStack = ( StackType_t * ) ( ( ( uint32_t ) pxTopOfStack ) & ~0xFUL );

    /* The frame the task function sees as its caller's: a null back chain
     * and the word where the task function may save its LR. */
    pxTopOfStack -= 4;
    memset( pxTopOfStack, 0, 4 * sizeof( StackType_t ) );

    /* The context vPortRestoreContext loads. */
    pxFrame = pxTopOfStack - portCTX_WORDS;
    memset( pxFrame, 0, portCTX_WORDS * sizeof( StackType_t ) );
    pxFrame[ portCTX_BACKCHAIN ] = ( StackType_t ) pxTopOfStack;
    pxFrame[ portCTX_SRR0 ] = ( StackType_t ) pxCode;
    pxFrame[ portCTX_SRR1 ] = ( StackType_t ) ( prvGetMSR() | portMSR_EE );
    pxFrame[ portCTX_LR ] = ( StackType_t ) prvTaskExitError;
    pxFrame[ portCTX_R3 ] = ( StackType_t ) pvParameters;

    return pxFrame;
}

/* PIT_0 channel 0 gives the tick. Its clock must be enabled in MC_ME
 * (PCTL30) before the scheduler starts. */
static void prvSetupTimerInterrupt( void )
{
    PIT_0.MCR.R = 0x00000001UL;     /* module on, timers stop in debug mode */
    PIT_0.TIMER[ 0 ].LDVAL.R = ( configPIT_CLOCK_HZ / configTICK_RATE_HZ ) - 1UL;
    PIT_0.TIMER[ 0 ].TFLG.R = 1UL;  /* clear a pending flag (w1c) */
    INTC_0.PSR[ portTICK_VECTOR ].R = ( uint16_t ) ( portPSR_CPU0 | portTICK_PRIORITY );
    PIT_0.TIMER[ 0 ].TCTRL.R = 0x00000003UL; /* TIE | TEN */
}

BaseType_t xPortStartScheduler( void )
{
    portDISABLE_INTERRUPTS();

    INTC_0.SSCIR[ portYIELD_VECTOR ].R = portSSCIR_CLR;
    INTC_0.PSR[ portYIELD_VECTOR ].R = ( uint16_t ) ( portPSR_CPU0 | portYIELD_PRIORITY );
    INTC_0.CPR0.R = 0UL;            /* tasks run at INTC priority 0 */

    prvSetupTimerInterrupt();

    uxCriticalNesting = 0UL;
    ulPortYieldRequired = 0UL;

    /* Starts the first task, which enables interrupts. Does not return. */
    vPortRestoreContext();

    return pdFALSE;
}

void vPortEndScheduler( void )
{
    /* Not supported: there is nothing to return to. */
    configASSERT( pdFALSE );
}

void vPortYield( void )
{
    INTC_0.SSCIR[ portYIELD_VECTOR ].R = portSSCIR_SET;

    /* With interrupts enabled, do not go on before the interrupt has been
     * taken: it clears the flag. Inside a critical section the interrupt
     * stays pending until the section ends. */
    if( ( prvGetMSR() & portMSR_EE ) != 0UL )
    {
        while( ( INTC_0.SSCIR[ portYIELD_VECTOR ].R & portSSCIR_CLR ) != 0U )
        {
        }
    }
}

void vPortYieldISR( void )
{
    INTC_0.SSCIR[ portYIELD_VECTOR ].R = portSSCIR_CLR;
    ulPortYieldRequired = 1UL;
}

void vPortTickISR( void )
{
    PIT_0.TIMER[ 0 ].TFLG.R = 1UL;  /* clear the flag (w1c) */

    if( xTaskIncrementTick() != pdFALSE )
    {
        ulPortYieldRequired = 1UL;
    }
}

void vPortEnterCritical( void )
{
    portDISABLE_INTERRUPTS();
    uxCriticalNesting++;
}

void vPortExitCritical( void )
{
    configASSERT( uxCriticalNesting != 0UL );
    uxCriticalNesting--;

    if( uxCriticalNesting == 0UL )
    {
        portENABLE_INTERRUPTS();
    }
}

uint32_t ulPortSetInterruptMask( void )
{
    uint32_t ulState = prvGetMSR() & portMSR_EE;

    portDISABLE_INTERRUPTS();
    return ulState;
}

void vPortClearInterruptMask( uint32_t ulState )
{
    if( ulState != 0UL )
    {
        portENABLE_INTERRUPTS();
    }
}
