/* sent_frame.c - SAE J2716 frame as tick counts.
 * Implements: HIL-SRS-015 */
#include "sent_frame.h"

static const uint8_t crc_table[16] =
    { 0, 13, 7, 10, 14, 3, 9, 4, 1, 12, 6, 11, 15, 2, 8, 5 };

static uint8_t nibble(uint32_t data24, uint32_t n)
{
    return (uint8_t)((data24 >> (20U - (4U * n))) & 0xFU);
}

uint8_t sent_crc4(uint32_t data24)
{
    uint8_t crc = 5U;
    uint32_t n;

    for (n = 0U; n < SENT_NIBBLES; n++) {
        crc = nibble(data24, n) ^ crc_table[crc];
    }
    return crc_table[crc];          /* the recommended, augmented form */
}

void sent_encode(uint8_t status, uint32_t data24, int bad_crc,
                 uint16_t pause_ticks, uint16_t pulse[SENT_PULSES])
{
    uint8_t crc = sent_crc4(data24);
    uint32_t n;

    if (bad_crc != 0) {
        crc ^= 0xFU;
    }
    pulse[0] = SENT_CAL_TICKS;
    pulse[1] = (uint16_t)(12U + (status & 0xFU));
    for (n = 0U; n < SENT_NIBBLES; n++) {
        pulse[2U + n] = (uint16_t)(12U + nibble(data24, n));
    }
    pulse[8] = (uint16_t)(12U + crc);
    pulse[9] = pause_ticks;
}
