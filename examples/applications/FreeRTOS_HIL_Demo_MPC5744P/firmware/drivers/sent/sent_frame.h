/* sent_frame.h - SAE J2716 frame as tick counts; no registers */
#ifndef SENT_FRAME_H
#define SENT_FRAME_H

#include <stdint.h>

#define SENT_NIBBLES   6U
/* calibration, status, six data, CRC, pause */
#define SENT_PULSES    10U
#define SENT_LOW_TICKS 5U
#define SENT_CAL_TICKS 56U

uint8_t sent_crc4(uint32_t data24);
/* Ticks from one falling edge to the next. bad_crc inverts the CRC. */
void sent_encode(uint8_t status, uint32_t data24, int bad_crc,
                 uint16_t pause_ticks, uint16_t pulse[SENT_PULSES]);

#endif
