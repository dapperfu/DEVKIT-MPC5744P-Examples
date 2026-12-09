/*
 * heartbeats.h - types, the serialisation and counter functions, the
 * diagnostics record and the task entry points of the Heartbeat example.
 *
 * Only <stdint.h> and heartbeat_config.h are included, so the host unit
 * tests (tests/test_counters.c, tests/test_serialization.c) compile
 * src/heartbeat_codec.c with this header as it is.
 */
#ifndef HEARTBEATS_H
#define HEARTBEATS_H

#include <stdint.h>

#include "heartbeat_config.h"

/* ------------------------------------------------------------------------
 * A frame on its way from a producer to CanTxTask
 * ---------------------------------------------------------------------- */
#define HB_MAX_DLC 8U

typedef struct {
    uint32_t release_ts;        /* timing_now() at the producer's release */
    uint16_t id;                /* standard identifier, 11 bits */
    uint8_t  dlc;               /* 0..8 */
    uint8_t  msg;               /* hb_msg_t, for the per-message counters */
    uint8_t  data[HB_MAX_DLC];
} hb_frame_t;

/* The four messages, in order of rate */
typedef enum {
    HB_MSG_U32_INC = 0,
    HB_MSG_U16_INC = 1,
    HB_MSG_U8_INC  = 2,
    HB_MSG_U8_DEC  = 3,
    HB_MSG_COUNT   = 4
} hb_msg_t;

/* ------------------------------------------------------------------------
 * Initial counter values. Implements: HB-CNT-003
 *
 * The image holds one constant record, heartbeat_initial_values. The SIL
 * rollover test patches a copy of the ELF there (big-endian: u32_inc at
 * offset 0, u16_inc at 4, u8_inc at 6, u8_dec at 7) instead of rebuilding.
 * ---------------------------------------------------------------------- */
typedef struct {
    uint32_t u32_inc;
    uint16_t u16_inc;
    uint8_t  u8_inc;
    uint8_t  u8_dec;
} hb_initial_values_t;

extern const volatile hb_initial_values_t heartbeat_initial_values;

/* ------------------------------------------------------------------------
 * Serialisation and counters (src/heartbeat_codec.c), free of any
 * hardware. Implements: HB-CAN-006, HB-CNT-002
 * ---------------------------------------------------------------------- */

/* Write the low len bytes of value to out[0..len-1], most significant
 * first (big-endian, Motorola), with shifts only. len is 1..4. */
void hb_put_be(uint32_t value, uint8_t len, uint8_t *out);

/* Read len bytes, most significant first, back into a value. */
uint32_t hb_get_be(const uint8_t *in, uint8_t len);

/* Fill a frame: identifier, DLC, the value in big-endian, zero padding. */
void hb_frame_make(hb_frame_t *frame, hb_msg_t msg, uint16_t id, uint8_t dlc,
                   uint32_t value, uint32_t release_ts);

/* The next value of each counter, modulo its width */
uint32_t hb_u32_next(uint32_t value);   /* 4294967295 -> 0 */
uint16_t hb_u16_next(uint16_t value);   /* 65535 -> 0 */
uint8_t  hb_u8_next(uint8_t value);     /* 255 -> 0 */
uint8_t  hb_u8_prev(uint8_t value);     /* 0 -> 255 */

/* ------------------------------------------------------------------------
 * Diagnostics. Implements: HB-TX-005, HB-TIM-002, HB-TIM-003, HB-MEM-006
 *
 * Every field is a 32-bit word, so a debugger, QMP or a test can read the
 * record as an array of big-endian words without the compiler's layout
 * rules. Times are counts of the 40 MHz time stamp counter (25 ns).
 * tests/conftest.py decodes this layout; keep the two in step.
 * ---------------------------------------------------------------------- */
#define HB_DIAG_MAGIC   0x48424447UL   /* "HBDG" */
#define HB_DIAG_VERSION 1UL

/* The periodic tasks, in the order of hb_diag_t.task[] */
typedef enum {
    HB_TASK_U32_INC   = 0,
    HB_TASK_U16_INC   = 1,
    HB_TASK_U8_INC    = 2,
    HB_TASK_U8_DEC    = 3,
    HB_TASK_LED_RED   = 4,
    HB_TASK_LED_GREEN = 5,
    HB_TASK_LED_BLUE  = 6,
    HB_TASK_COUNT     = 7
} hb_task_t;

typedef struct {
    uint32_t releases;          /* loop iterations */
    uint32_t missed;            /* xTaskDelayUntil() returned pdFALSE */
    uint32_t period_min;        /* time between two releases */
    uint32_t period_max;
    int32_t  dev_sum;           /* sum of (period - nominal) */
    uint32_t dev_sq_hi;         /* sum of (period - nominal)^2, 64 bits */
    uint32_t dev_sq_lo;
    int32_t  phase_last;        /* release - (first release + n * nominal) */
    int32_t  phase_min;
    int32_t  phase_max;
    uint32_t stack_free_min;    /* uxTaskGetStackHighWaterMark(), words */
} hb_task_timing_t;

typedef struct {
    uint32_t queued;            /* put into the transmit queue */
    uint32_t overflow;          /* the queue was full: dropped */
    uint32_t sent;              /* transmit complete interrupt */
    uint32_t aborted;           /* mailbox taken back after a timeout */
} hb_msg_stats_t;

typedef struct {
    uint32_t magic;
    uint32_t version;
    hb_task_timing_t task[HB_TASK_COUNT];
    hb_msg_stats_t msg[HB_MSG_COUNT];
    uint32_t queue_high_water;  /* most frames waiting at once */
    uint32_t tx_timeouts;       /* no mailbox freed in CAN_TX_MAILBOX_TIMEOUT_MS */
    uint32_t can_error_irqs;    /* CAN_ESR1[ERRINT] */
    uint32_t can_bus_off;       /* CAN_ESR1[BOFFINT] */
    uint32_t can_ecr_last;      /* CAN_ECR at the last error interrupt */
    uint32_t can_esr1_last;     /* CAN_ESR1 at the last error interrupt */
    uint32_t submit_min;        /* producer release -> mailbox write */
    uint32_t submit_max;
    uint32_t submit_sum;
    uint32_t submit_count;
    uint32_t can_tx_stack_free_min;
    uint32_t idle_stack_free_min;
    uint32_t idle_hook_calls;
} hb_diag_t;

extern volatile hb_diag_t heartbeat_diag;

/* ------------------------------------------------------------------------
 * Tasks (src/heartbeat_tasks.c, src/led_tasks.c, src/can_tx_task.c)
 * ---------------------------------------------------------------------- */

/* Create the static queue, semaphore and all eight tasks. Call once,
 * before vTaskStartScheduler(). Stops in fatal() when one fails. */
void heartbeat_create_tasks(void);
void led_create_tasks(void);
void can_tx_create(void);

/* Put a frame into the transmit queue without waiting (producers).
 * Implements: HB-TX-002 */
void can_tx_submit(const hb_frame_t *frame);

/* Stack high-water marks. Implements: HB-MEM-006
 * Every task registers its handle; the idle hook measures one stack per
 * call (uxTaskGetStackHighWaterMark() scans the stack, which is too slow
 * for the periodic paths) and keeps the result in heartbeat_diag. The
 * handle is a TaskHandle_t, passed as void * so that this header needs
 * no FreeRTOS header. */
#define HB_STACK_CAN_TX  ((uint32_t)HB_TASK_COUNT)        /* 7 */
#define HB_STACK_IDLE    ((uint32_t)HB_TASK_COUNT + 1U)   /* 8 */
#define HB_STACK_COUNT   ((uint32_t)HB_TASK_COUNT + 2U)
void hb_stack_watch(uint32_t which, void *task_handle);

/* Account one release of a periodic task: period, phase, missed deadline */
void hb_task_release(hb_task_t task, uint32_t now, uint32_t nominal,
                     int delayed);

/* Something went wrong: red LED on, interrupts off, stop (src/main.c) */
void fatal(void);

#endif /* HEARTBEATS_H */
