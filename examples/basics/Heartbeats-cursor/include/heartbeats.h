/*
 * heartbeats.h - frames, counters, diagnostics and task entry points.
 *
 * This header is host-compilable. It does not include device or FreeRTOS
 * headers. The counter object is one aggregate with a non-zero byte so the
 * whole object is initialized data: a SIL test can patch a copy of the ELF.
 *
 * Implements: HB-CAN-006, HB-CNT-001, HB-CNT-002, HB-CNT-003, HB-MEM-006
 */
#ifndef HEARTBEATS_H
#define HEARTBEATS_H

#include <stdint.h>

#include "heartbeat_config.h"

typedef struct {
    uint32_t queued_stamp;
    uint16_t id;
    uint8_t dlc;
    uint8_t data[4];
    uint8_t pad;
} heartbeat_frame_t;

typedef struct {
    uint32_t u32;
    uint16_t u16;
    uint8_t u8_inc;
    uint8_t u8_dec;
} heartbeat_counters_t;

typedef enum {
    HB_TASK_U32 = 0,
    HB_TASK_U16,
    HB_TASK_U8_INC,
    HB_TASK_U8_DEC,
    HB_TASK_LED_RED,
    HB_TASK_LED_GREEN,
    HB_TASK_LED_BLUE,
    HB_TASK_CAN_TX,
    HB_TASK_COUNT
} heartbeat_task_id_t;

typedef struct {
    uint32_t releases;
    uint32_t missed;
    uint32_t periods;
    uint32_t period_min_pit;
    uint32_t period_max_pit;
    int64_t period_dev_sum;
    uint64_t period_dev_sumsq;
    int32_t phase_last_ticks;
    int32_t phase_min_ticks;
    int32_t phase_max_ticks;
    uint32_t stack_free_words;
    uint8_t last_level;
} heartbeat_task_diag_t;

typedef struct {
    uint32_t queued;
    uint32_t submitted;
    uint32_t sent;
    uint32_t dropped;
    uint32_t aborted;
    uint32_t latency_samples;
    uint32_t latency_min_pit;
    uint32_t latency_max_pit;
    uint64_t latency_sum_pit;
} heartbeat_msg_diag_t;

typedef struct {
    heartbeat_task_diag_t task[HB_TASK_COUNT];
    heartbeat_msg_diag_t msg[HEARTBEAT_MSG_COUNT];
    uint32_t queue_high_water;
    uint32_t queue_overflow;
    uint32_t flexcan_errors;
    uint32_t flexcan_busoff;
    uint32_t flexcan_esr1;
    uint32_t flexcan_ecr;
    uint32_t tick;
    uint32_t stack_overflow;
    uint32_t idle_stack_free_words;
    uint8_t led_red;
    uint8_t led_green;
    uint8_t led_blue;
} heartbeat_diag_t;

extern volatile heartbeat_counters_t heartbeat_counters;
extern volatile heartbeat_diag_t heartbeat_diag;

void heartbeat_store_u8(uint8_t *dst, uint8_t value);
void heartbeat_store_u16(uint8_t *dst, uint16_t value);
void heartbeat_store_u32(uint8_t *dst, uint32_t value);

uint32_t heartbeat_step_u32(uint32_t value);
uint16_t heartbeat_step_u16(uint16_t value);
uint8_t heartbeat_step_u8_inc(uint8_t value);
uint8_t heartbeat_step_u8_dec(uint8_t value);

void heartbeat_timebase_start(void);
uint32_t heartbeat_pit_now(void);
unsigned heartbeat_message_index(uint16_t id);
void heartbeat_note_release(heartbeat_task_id_t id,
                            int delayed,
                            uint32_t period_ms,
                            uint32_t pit_now,
                            uint32_t pit_prev,
                            int have_prev,
                            int32_t phase_ticks);
void heartbeat_note_latency(unsigned msg, uint32_t latency_pit);

void heartbeat_can_init(void);
int heartbeat_queue_frame(const heartbeat_frame_t *frame);

void HeartbeatU32Task(void *arg);
void HeartbeatU16Task(void *arg);
void HeartbeatU8IncTask(void *arg);
void HeartbeatU8DecTask(void *arg);
void LedRedTask(void *arg);
void LedGreenTask(void *arg);
void LedBlueTask(void *arg);
void CanTxTask(void *arg);

#endif /* HEARTBEATS_H */
