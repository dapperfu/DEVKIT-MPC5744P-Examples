/* packet.c - test packets on the UART, byte order on CAN.
 * Implements: HIL-SRS-009, HIL-SRS-014 */
#include <string.h>
#include "packet.h"

uint16_t crc16(const uint8_t *p, uint32_t n)
{
    uint32_t crc = 0xFFFFU;
    uint32_t i;
    uint32_t b;

    for (i = 0U; i < n; i++) {
        crc ^= (uint32_t)p[i] << 8;
        for (b = 0U; b < 8U; b++) {
            crc = ((crc & 0x8000U) != 0U) ? ((crc << 1) ^ 0x1021U) : (crc << 1);
        }
        crc &= 0xFFFFU;
    }
    return (uint16_t)crc;
}

uint32_t packet_build(uint8_t *out, uint8_t type, const uint8_t *payload,
                      uint32_t len)
{
    uint16_t crc;

    if (len > PKT_PAYLOAD) {
        len = PKT_PAYLOAD;
    }
    out[0] = 0xA5U;
    out[1] = 0x5AU;
    out[2] = type;
    out[3] = (uint8_t)len;
    if (len != 0U) {
        memcpy(&out[4], payload, len);
    }
    crc = crc16(&out[2], len + 2U);
    out[4U + len] = (uint8_t)(crc >> 8);
    out[5U + len] = (uint8_t)(crc & 0xFFU);
    return len + PKT_OVERHEAD;
}

void packet_reset(packet_rx_t *rx)
{
    rx->n = 0U;
}

int packet_feed(packet_rx_t *rx, uint8_t byte)
{
    uint32_t len;

    if ((rx->n == 0U) && (byte != 0xA5U)) {
        return 0;
    }
    if ((rx->n == 1U) && (byte != 0x5AU)) {
        rx->n = (byte == 0xA5U) ? 1U : 0U;
        return 0;
    }
    if ((rx->n == 3U) && (byte > PKT_PAYLOAD)) {
        rx->n = 0U;
        return 0;
    }
    rx->buf[rx->n] = byte;
    rx->n++;
    if (rx->n < PKT_OVERHEAD) {
        return 0;
    }
    len = rx->buf[3];
    if (rx->n < (len + PKT_OVERHEAD)) {
        return 0;
    }
    rx->n = 0U;
    return (crc16(&rx->buf[2], len + 2U) ==
            (((uint32_t)rx->buf[4U + len] << 8) | rx->buf[5U + len])) ? 1 : -1;
}

void pattern_fill(uint8_t *p, uint32_t n, pattern_t pattern, uint16_t *seed)
{
    uint32_t i;
    uint32_t b;

    for (i = 0U; i < n; i++) {
        switch (pattern) {
        case PAT_55:
            p[i] = 0x55U;
            break;
        case PAT_AA:
            p[i] = 0xAAU;
            break;
        case PAT_WALK1:
            p[i] = (uint8_t)(1U << (i % 8U));
            break;
        case PAT_WALK0:
            p[i] = (uint8_t)~(1U << (i % 8U));
            break;
        default:                    /* x^16 + x^14 + x^13 + x^11 + 1 */
            if (*seed == 0U) {
                *seed = 0xACE1U;
            }
            for (b = 0U; b < 8U; b++) {
                *seed = (uint16_t)((*seed >> 1) ^
                                   (((*seed & 1U) != 0U) ? 0xB400U : 0U));
            }
            p[i] = (uint8_t)*seed;
            break;
        }
    }
}

void put_le16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

void put_le32(uint8_t *p, uint32_t v)
{
    put_le16(p, v);
    put_le16(&p[2], v >> 16);
}

void put_lef32(uint8_t *p, float v)
{
    uint32_t u;

    memcpy(&u, &v, sizeof u);
    put_le32(p, u);
}

uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

uint32_t sat16(float v)
{
    if (!(v > 0.0f)) {
        return 0U;
    }
    return (v >= 65535.0f) ? 65535U : (uint32_t)(v + 0.5f);
}
