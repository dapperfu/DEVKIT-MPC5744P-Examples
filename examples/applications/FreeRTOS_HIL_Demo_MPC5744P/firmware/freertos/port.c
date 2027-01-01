/*
 * FreeRTOS port for the MPC5744P (e200z4251n3 core, VLE only).
 * That of FreeRTOS_XCP_MPC5744P (see portmacro.h there for how it works), with
 * the tick from STM_0 in place of PIT_0, and tickless idle.
 * Implements: HIL-SRS-024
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
#define portTICK_VECTOR          36      /* STM_0 channel 0 */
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

/* portasm.S: enable interrupts, wait for one, disable them. */
extern void vPortWait( void );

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

/*
 * The tick is a compare of channel 0 of STM_0, which runs freely: tick n is
 * due at a fixed count, however long the core slept or an interrupt took, so
 * that the tick count does not drift. main() has started STM_0.
 */
#define portCOUNTS_PER_TICK      ( configSTM_CLOCK_HZ / configTICK_RATE_HZ )
#define portMARGIN_COUNTS        40UL   /* 1 us: a compare this close may be missed */
#define portMAX_SUPPRESSED_TICKS ( 0x80000000UL / portCOUNTS_PER_TICK )

static uint32_t ulLastTick;             /* STM count of the last tick counted */
static volatile uint32_t ulSleeping;
volatile uint32_t ulPortTickInterrupts;
volatile uint32_t ulPortTicksSuppressed;

static void prvNextTick( uint32_t ulTicks )
{
    uint32_t ulCompare = ulLastTick + ( ulTicks * portCOUNTS_PER_TICK );

    if( ( int32_t ) ( ulCompare - STM_0.CNT.R ) < ( int32_t ) portMARGIN_COUNTS )
    {
        ulCompare = STM_0.CNT.R + portMARGIN_COUNTS;
    }
    STM_0.CHANNEL[ 0 ].CMP.R = ulCompare;
}

static void prvSetupTimerInterrupt( void )
{
    ulLastTick = STM_0.CNT.R;
    STM_0.CHANNEL[ 0 ].CCR.R = 0UL;
    STM_0.CHANNEL[ 0 ].CIR.R = 1UL;
    prvNextTick( 1UL );
    INTC_0.PSR[ portTICK_VECTOR ].R = ( uint16_t ) ( portPSR_CPU0 | portTICK_PRIORITY );
    STM_0.CHANNEL[ 0 ].CCR.R = 1UL;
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
    STM_0.CHANNEL[ 0 ].CIR.R = 1UL; /* clear the flag (w1c) */
    ulPortTickInterrupts++;

    if( ulSleeping != 0UL )
    {
        return;                     /* the idle task counts the ticks */
    }
    while( ( STM_0.CNT.R - ulLastTick ) >= portCOUNTS_PER_TICK )
    {
        ulLastTick += portCOUNTS_PER_TICK;
        if( xTaskIncrementTick() != pdFALSE )
        {
            ulPortYieldRequired = 1UL;
        }
    }
    prvNextTick( 1UL );
}

/*
 * Tickless idle. The idle task calls this with the scheduler suspended, when
 * no task is due for xExpectedIdleTime ticks. The compare moves to the end
 * of that time and the core waits for it or any other interrupt.
 *
 * An interrupt that is taken between "wrteei 1" and "wait" would leave the
 * core waiting for the one after it: portasm.S then steps over the wait.
 */
void vPortSuppressTicksAndSleep( uint32_t ulExpected )
{
    uint32_t ulTicks;

    if( ulExpected > portMAX_SUPPRESSED_TICKS )
    {
        ulExpected = portMAX_SUPPRESSED_TICKS;
    }

    portDISABLE_INTERRUPTS();
    if( ( eTaskConfirmSleepModeStatus() == eAbortSleep ) ||
        ( ( STM_0.CNT.R - ulLastTick ) >= portCOUNTS_PER_TICK ) )
    {
        portENABLE_INTERRUPTS();
        return;
    }

    ulSleeping = 1UL;
    prvNextTick( ulExpected );
    vPortWait();                    /* returns with interrupts disabled */
    ulSleeping = 0UL;

    ulTicks = ( STM_0.CNT.R - ulLastTick ) / portCOUNTS_PER_TICK;
    if( ulTicks > ulExpected )
    {
        ulTicks = ulExpected;       /* the tick interrupt counts the rest */
    }
    ulLastTick += ulTicks * portCOUNTS_PER_TICK;
    STM_0.CHANNEL[ 0 ].CIR.R = 1UL;
    prvNextTick( 1UL );
    vTaskStepTick( ( TickType_t ) ulTicks );
    ulPortTicksSuppressed += ulTicks;
    portENABLE_INTERRUPTS();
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
