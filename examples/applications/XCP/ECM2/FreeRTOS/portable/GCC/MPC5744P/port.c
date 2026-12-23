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

#if ( configUSE_TICKLESS_IDLE == 1 )
/* Set while vPortSuppressTicksAndSleep() has stretched the tick period:
 * the tick interrupt then only records that the long period ran out. */
static volatile uint32_t ulTicklessSleeping = 0UL;
static volatile uint32_t ulTicklessExpired = 0UL;
#endif

void vPortTickISR( void )
{
    PIT_0.TIMER[ 0 ].TFLG.R = 1UL;  /* clear the flag (w1c) */

    #if ( configUSE_TICKLESS_IDLE == 1 )
        if( ulTicklessSleeping != 0UL )
        {
            ulTicklessExpired = 1UL;
            return;
        }
    #endif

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

#if ( configUSE_TICKLESS_IDLE == 1 )

#define portPIT_COUNTS_PER_TICK    ( configPIT_CLOCK_HZ / configTICK_RATE_HZ )
#define portMAX_SUPPRESSED_TICKS   ( 0xFFFFFFFFUL / portPIT_COUNTS_PER_TICK )

/* Start PIT_0 channel 0 counting down from ulFirst, then reload with the
 * period of one tick. A disabled-then-enabled timer loads LDVAL at once; a
 * LDVAL written while it runs is used from the next reload on. */
static void prvPitRestart( uint32_t ulFirst )
{
    PIT_0.TIMER[ 0 ].TCTRL.R = 0x00000000UL;
    PIT_0.TIMER[ 0 ].LDVAL.R = ulFirst - 1UL;
    PIT_0.TIMER[ 0 ].TCTRL.R = 0x00000003UL; /* TIE | TEN */
    PIT_0.TIMER[ 0 ].LDVAL.R = portPIT_COUNTS_PER_TICK - 1UL;
}

/*
 * Tickless idle: the idle task calls this when no task is ready for
 * xExpectedIdleTime ticks. The tick interrupt is moved to the end of that
 * time, the core waits (e200 "wait") for any interrupt, and the tick count
 * is then advanced by the whole ticks that went by. The PIT runs from the
 * 40 MHz peripheral clock, so the tick keeps its rate; a few counts per
 * sleep are lost while the timer is reprogrammed.
 */
void vPortSuppressTicksAndSleep( TickType_t xExpectedIdleTime )
{
    uint32_t ulRemaining;
    uint32_t ulSleepCounts;
    uint32_t ulElapsed;
    uint32_t ulCompleted;

    if( xExpectedIdleTime > ( TickType_t ) portMAX_SUPPRESSED_TICKS )
    {
        xExpectedIdleTime = ( TickType_t ) portMAX_SUPPRESSED_TICKS;
    }

    portDISABLE_INTERRUPTS();

    if( eTaskConfirmSleepModeStatus() == eAbortSleep )
    {
        portENABLE_INTERRUPTS();
        return;
    }

    /* Counts left of the current tick, plus the ticks to skip */
    ulRemaining = PIT_0.TIMER[ 0 ].CVAL.R + 1UL;
    if( ( PIT_0.TIMER[ 0 ].TFLG.R & 1UL ) != 0UL )
    {
        /* The tick is pending: let it be counted, sleep next time */
        portENABLE_INTERRUPTS();
        return;
    }
    ulSleepCounts = ulRemaining + ( ( uint32_t ) xExpectedIdleTime - 1UL ) * portPIT_COUNTS_PER_TICK;

    ulTicklessExpired = 0UL;
    ulTicklessSleeping = 1UL;
    prvPitRestart( ulSleepCounts );

    /* Sleep until an interrupt: the PIT at the end of the idle time, or
     * any other (CAN). Interrupts are on while waiting and run at once. */
    __asm__ volatile ( "wrteei 1\n\twait\n\twrteei 0" ::: "memory" );

    if( ( ( PIT_0.TIMER[ 0 ].TFLG.R & 1UL ) != 0UL ) || ( ulTicklessExpired != 0UL ) )
    {
        /* The whole idle time went by */
        PIT_0.TIMER[ 0 ].TFLG.R = 1UL;
        prvPitRestart( portPIT_COUNTS_PER_TICK );
        ulCompleted = ( uint32_t ) xExpectedIdleTime;
    }
    else
    {
        /* Woken early: count the whole ticks, keep the partial one */
        ulElapsed = ulSleepCounts - ( PIT_0.TIMER[ 0 ].CVAL.R + 1UL );
        if( ulElapsed < ulRemaining )
        {
            ulCompleted = 0UL;
            prvPitRestart( ulRemaining - ulElapsed );
        }
        else
        {
            ulElapsed -= ulRemaining;
            ulCompleted = 1UL + ( ulElapsed / portPIT_COUNTS_PER_TICK );
            prvPitRestart( portPIT_COUNTS_PER_TICK - ( ulElapsed % portPIT_COUNTS_PER_TICK ) );
        }
    }

    ulTicklessSleeping = 0UL;
    vTaskStepTick( ( TickType_t ) ulCompleted );

    portENABLE_INTERRUPTS();
}

#endif /* configUSE_TICKLESS_IDLE */
