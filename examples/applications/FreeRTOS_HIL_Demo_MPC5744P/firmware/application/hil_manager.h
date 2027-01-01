/* hil_manager.h - the self-tests and the task that runs them */
#ifndef HIL_MANAGER_H
#define HIL_MANAGER_H

#include <stdint.h>

/* Test numbers: index in HIL_TestResult, bit in the masks.
 * host/hil_tests.py has the same list. */
enum {
    T_GPIO_STATE = 0,   /* HIL-GPIO-001 */
    T_GPIO_EDGES,       /* HIL-GPIO-002 */
    T_GPIO_BLINK,       /* HIL-GPIO-003 */
    T_PWM_FREQ,         /* HIL-PWM-001 */
    T_PWM_DUTY,         /* HIL-PWM-002 */
    T_PWM_FREQ_SWEEP,   /* HIL-PWM-003 */
    T_PWM_DUTY_SWEEP,   /* HIL-PWM-004 */
    T_PWM_FAULT,        /* HIL-PWM-005 */
    T_ETM_CAPTURE,      /* HIL-ETM-001 */
    T_ETM_COUNT,        /* HIL-ETM-002 */
    T_ETM_MISSING,      /* HIL-ETM-003 */
    T_ADC_RAILS,        /* ADC-001, ADC-002 */
    T_ADC_STATIC,       /* HIL-ADC-001 */
    T_ADC_MATCH,        /* HIL-ADC-002 */
    T_ADC_STEP,         /* ADC-012 */
    T_ADC_SINE,         /* ADC-011 */
    T_ADC_TIME,         /* ADC-005, ADC-006 */
    T_CTU_TRIGGER,      /* HIL-CTU-001 */
    T_UART_PATTERNS,    /* HIL-UART-001 */
    T_UART_BAUD,        /* HIL-UART-002 */
    T_UART_LIMITS,      /* UART-009, UART-012 */
    T_SENT_FRAMES,      /* HIL-SENT-001 */
    T_SENT_BAD_CRC,     /* HIL-SENT-002 */
    T_PIT_PERIOD,       /* PIT period and jitter */
    T_RTOS_DEADLINES,   /* HIL-RTOS-001 */
    T_RTOS_STACKS,      /* HIL-RTOS-002 */
    T_COUNT
};

typedef enum { RES_NOT_RUN = 0, RES_PASS, RES_FAIL, RES_SKIPPED } result_t;
typedef enum { ST_DISARMED = 0, ST_ARMED, ST_RUNNING, ST_PASSED, ST_FAILED } hil_state_t;
typedef enum { CMD_NONE = 0, CMD_START, CMD_STOP, CMD_CLEAR, CMD_COMM } hil_cmd_t;
typedef enum { ACK_OK = 0, ACK_NOT_ARMED, ACK_UNKNOWN, ACK_BUSY } hil_ack_t;

/* From a CAN message or a switch. mask 0 keeps HIL_TestSelect. */
hil_ack_t hil_request(uint32_t cmd, uint32_t mask);
void hil_manager_task(void *arg);

#endif
