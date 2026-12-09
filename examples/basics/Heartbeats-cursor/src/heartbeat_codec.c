/*
 * heartbeat_codec.c - big-endian stores and unsigned steps.
 *
 * Shifts only. The host tests compile this file without the device headers.
 *
 * Implements: HB-CAN-006, HB-CNT-001, HB-CNT-002
 */
#include "heartbeats.h"

typedef char heartbeat_frame_size_ok[(sizeof(heartbeat_frame_t) == 12U) ? 1 : -1];
typedef char heartbeat_counters_size_ok[(sizeof(heartbeat_counters_t) == 8U) ? 1 : -1];

void heartbeat_store_u8(uint8_t *dst, uint8_t value)
{
    dst[0] = value;
}

void heartbeat_store_u16(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t)(value >> 8);
    dst[1] = (uint8_t)value;
}

void heartbeat_store_u32(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)(value >> 24);
    dst[1] = (uint8_t)(value >> 16);
    dst[2] = (uint8_t)(value >> 8);
    dst[3] = (uint8_t)value;
}

uint32_t heartbeat_step_u32(uint32_t value)
{
    return value + 1U;
}

uint16_t heartbeat_step_u16(uint16_t value)
{
    return (uint16_t)(value + 1U);
}

uint8_t heartbeat_step_u8_inc(uint8_t value)
{
    return (uint8_t)(value + 1U);
}

uint8_t heartbeat_step_u8_dec(uint8_t value)
{
    return (uint8_t)(value - 1U);
}
