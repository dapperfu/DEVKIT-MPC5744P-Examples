/*
 * @file heartbeat.h
 * @brief Four absolute CAN heartbeat counters.
 *
 * The arithmetic is host-testable. The FreeRTOS task is in heartbeat.c
 * and is not part of the host build. Spec sections 2 and 6.
 * Verifies: HBC-T001, HBC-T002, HBC-T003, HBC-T004, HBC-T005, HBC-T006,
 * HBC-T012, HBC-T013.
 */
#ifndef HEARTBEAT_H
#define HEARTBEAT_H

#include <stdint.h>

#include "heartbeat_config.h"

/** @brief One heartbeat counter and its absolute deadline, in ticks. */
typedef struct hbc_counter_s {
    uint16_t value;
    uint16_t can_id;
    uint32_t modulus;
    uint32_t deadline;
    uint32_t period;
    uint32_t overruns;
    uint8_t decrement;
    uint8_t dlc;
} hbc_counter_t;

/** @brief One frame ready to hand to a transmit mailbox. */
typedef struct hbc_frame_s {
    uint16_t can_id;
    uint8_t slot;
    uint8_t dlc;
    uint8_t data[2];
    uint32_t missed;
} hbc_frame_t;

/**
 * @brief Load the four counters at their spec initial values.
 * @param slots Array of HBC_SLOT_COUNT counters.
 * @note All four deadlines start at tick 0 so the first release sends
 *       the initial value.
 */
void hbc_counters_init(hbc_counter_t *slots);

/**
 * @brief Store a counter in little-endian payload bytes.
 * @param data Destination. Must hold dlc bytes.
 * @param value Counter value.
 * @param dlc 1 or 2.
 */
void hbc_store_le(uint8_t *data, uint16_t value, uint8_t dlc);

/**
 * @brief Service one counter if its deadline is due.
 * @param counter Counter to update.
 * @param now     Current kernel tick.
 * @param frame   Filled when a frame is produced.
 * @return 1 when a frame was produced, otherwise 0.
 * @note A late wake sends one frame. The counter moves by every missed
 *       period and the deadline returns to the same grid. It is not
 *       rebuilt as now + period.
 */
int hbc_counter_service(hbc_counter_t *counter, uint32_t now,
                        hbc_frame_t *frame);

/**
 * @brief Service every due counter, lowest CAN id first.
 * @param slots  Counters in CAN id order.
 * @param count  Number of counters.
 * @param now    Current kernel tick.
 * @param frames Output array.
 * @param max_frames Capacity of frames.
 * @return The number of frames written.
 */
uint32_t hbc_counters_service(hbc_counter_t *slots, uint32_t count,
                              uint32_t now, hbc_frame_t *frames,
                              uint32_t max_frames);

/**
 * @brief Earliest absolute deadline in the set.
 * @param slots Counters.
 * @param count Number of counters. Must be at least 1.
 * @return The deadline tick.
 */
uint32_t hbc_next_deadline(const hbc_counter_t *slots, uint32_t count);

/** @brief Create the static heartbeat task. Target build only. */
void heartbeat_create_task(void);

#endif /* HEARTBEAT_H */
