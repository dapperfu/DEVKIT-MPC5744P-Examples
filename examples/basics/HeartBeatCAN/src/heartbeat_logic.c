/*
 * @file heartbeat_logic.c
 * @brief Counter, deadline, and little-endian payload arithmetic.
 *
 * No hardware and no FreeRTOS. The host tests compile this file as it is.
 * Spec sections 2.2, 2.3, and 6.2. Verifies: HBC-T001 through HBC-T006,
 * HBC-T013.
 */
#include "heartbeat.h"

void hbc_counters_init(hbc_counter_t *slots)
{
    slots[0].value = (uint16_t)HBC_U8_INIT;
    slots[0].can_id = (uint16_t)HBC_ID_U8_INC;
    slots[0].modulus = 256U;
    slots[0].deadline = 0U;
    slots[0].period = HBC_PERIOD_U8_INC_MS;
    slots[0].overruns = 0U;
    slots[0].decrement = 0U;
    slots[0].dlc = HBC_DLC_U8;

    slots[1].value = (uint16_t)HBC_U8_DEC_INIT;
    slots[1].can_id = (uint16_t)HBC_ID_U8_DEC;
    slots[1].modulus = 256U;
    slots[1].deadline = 0U;
    slots[1].period = HBC_PERIOD_U8_DEC_MS;
    slots[1].overruns = 0U;
    slots[1].decrement = 1U;
    slots[1].dlc = HBC_DLC_U8;

    slots[2].value = (uint16_t)HBC_U16_INIT;
    slots[2].can_id = (uint16_t)HBC_ID_U16_INC;
    slots[2].modulus = 65536U;
    slots[2].deadline = 0U;
    slots[2].period = HBC_PERIOD_U16_INC_MS;
    slots[2].overruns = 0U;
    slots[2].decrement = 0U;
    slots[2].dlc = HBC_DLC_U16;

    slots[3].value = (uint16_t)HBC_U16_DEC_INIT;
    slots[3].can_id = (uint16_t)HBC_ID_U16_DEC;
    slots[3].modulus = 65536U;
    slots[3].deadline = 0U;
    slots[3].period = HBC_PERIOD_U16_DEC_MS;
    slots[3].overruns = 0U;
    slots[3].decrement = 1U;
    slots[3].dlc = HBC_DLC_U16;
}

void hbc_store_le(uint8_t *data, uint16_t value, uint8_t dlc)
{
    data[0] = (uint8_t)(value & 0xFFU);
    if (dlc >= 2U) {
        data[1] = (uint8_t)((value >> 8) & 0xFFU);
    }
}

/** @brief value moved by steps, modulo modulus, in the counter's direction. */
static uint16_t hbc_step(uint16_t value, uint32_t steps, uint32_t modulus,
                         uint8_t decrement)
{
    uint32_t wrapped;
    uint32_t next;
    uint16_t result;

    wrapped = steps % modulus;
    if (decrement != 0U) {
        next = ((uint32_t)value + modulus - wrapped) % modulus;
    } else {
        next = ((uint32_t)value + wrapped) % modulus;
    }
    result = (uint16_t)next;
    return result;
}

int hbc_counter_service(hbc_counter_t *counter, uint32_t now,
                        hbc_frame_t *frame)
{
    int32_t late;
    uint32_t periods;
    uint16_t send_value;
    int produced;

    produced = 0;
    if (counter->period != 0U) {
        late = (int32_t)(now - counter->deadline);
        if (late >= 0) {
            periods = ((uint32_t)late / counter->period) + 1U;
            send_value = hbc_step(counter->value, periods - 1U,
                                  counter->modulus, counter->decrement);
            counter->value = hbc_step(counter->value, periods,
                                      counter->modulus, counter->decrement);
            counter->deadline = counter->deadline + (periods * counter->period);
            if (periods > 1U) {
                counter->overruns += (periods - 1U);
            }
            frame->can_id = counter->can_id;
            frame->dlc = counter->dlc;
            frame->missed = periods - 1U;
            frame->data[0] = 0U;
            frame->data[1] = 0U;
            hbc_store_le(frame->data, send_value, counter->dlc);
            produced = 1;
        }
    }
    return produced;
}

uint32_t hbc_counters_service(hbc_counter_t *slots, uint32_t count,
                              uint32_t now, hbc_frame_t *frames,
                              uint32_t max_frames)
{
    uint32_t i;
    uint32_t written;

    written = 0U;
    for (i = 0U; (i < count) && (written < max_frames); i++) {
        if (hbc_counter_service(&slots[i], now, &frames[written]) != 0) {
            frames[written].slot = (uint8_t)i;
            written++;
        }
    }
    return written;
}

uint32_t hbc_next_deadline(const hbc_counter_t *slots, uint32_t count)
{
    uint32_t i;
    uint32_t best;
    int32_t delta;

    best = slots[0].deadline;
    for (i = 1U; i < count; i++) {
        delta = (int32_t)(slots[i].deadline - best);
        if (delta < 0) {
            best = slots[i].deadline;
        }
    }
    return best;
}
