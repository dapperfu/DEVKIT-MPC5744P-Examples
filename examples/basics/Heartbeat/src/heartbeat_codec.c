/*
 * heartbeat_codec.c - serialisation of the counters into CAN payloads and
 * the counters' modulo arithmetic. No hardware, no FreeRTOS: the host unit
 * tests compile this file as it is.
 *
 * Implements: HB-CAN-006, HB-CNT-002
 */
#include "heartbeats.h"

void hb_put_be(uint32_t value, uint8_t len, uint8_t *out)
{
    uint8_t i;

    /* Byte i holds bits 8*(len-1-i) .. 8*(len-1-i)+7: the most significant
     * byte first, whatever the byte order of the CPU. */
    for (i = 0U; i < len; i++) {
        out[i] = (uint8_t)((value >> (8U * (uint32_t)(len - 1U - i))) & 0xFFU);
    }
}

uint32_t hb_get_be(const uint8_t *in, uint8_t len)
{
    uint32_t value = 0U;
    uint8_t i;

    for (i = 0U; i < len; i++) {
        value = (value << 8U) | (uint32_t)in[i];
    }
    return value;
}

void hb_frame_make(hb_frame_t *frame, hb_msg_t msg, uint16_t id, uint8_t dlc,
                   uint32_t value, uint32_t release_ts)
{
    uint8_t i;

    frame->release_ts = release_ts;
    frame->id = (uint16_t)(id & 0x7FFU);
    frame->dlc = dlc;
    frame->msg = (uint8_t)msg;
    for (i = 0U; i < HB_MAX_DLC; i++) {
        frame->data[i] = 0U;
    }
    hb_put_be(value, dlc, frame->data);
}

/* Unsigned arithmetic wraps modulo 2^N (C99 6.2.5p9). The casts make the
 * narrow results explicit: uint8_t and uint16_t promote to int first. */
uint32_t hb_u32_next(uint32_t value)
{
    return value + 1U;
}

uint16_t hb_u16_next(uint16_t value)
{
    return (uint16_t)(value + 1U);
}

uint8_t hb_u8_next(uint8_t value)
{
    return (uint8_t)(value + 1U);
}

uint8_t hb_u8_prev(uint8_t value)
{
    return (uint8_t)(value - 1U);
}
