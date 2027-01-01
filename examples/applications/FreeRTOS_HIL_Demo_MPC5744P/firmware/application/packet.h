/* packet.h - test packets on the UART, byte order on CAN; no hardware
 *
 * A5 5A | type | length | payload, 0 to 64 bytes | CRC-16 high, low
 * CRC-16/CCITT-FALSE over type, length and payload.
 */
#ifndef PACKET_H
#define PACKET_H

#include <stdint.h>

#define PKT_PAYLOAD   64U
#define PKT_OVERHEAD  6U
#define PKT_MAX       (PKT_PAYLOAD + PKT_OVERHEAD)
#define PKT_ECHO      0x01U     /* request; the answer is type | 0x80 */
#define PKT_LOOP      0x02U     /* the board to itself, over the jumper */
#define PKT_STATUS    0x03U

typedef enum { PAT_55 = 0, PAT_AA, PAT_WALK1, PAT_WALK0, PAT_PRBS, PATTERNS } pattern_t;

typedef struct {
    uint8_t buf[PKT_MAX];
    uint32_t n;
} packet_rx_t;

uint16_t crc16(const uint8_t *p, uint32_t n);
uint32_t packet_build(uint8_t *out, uint8_t type, const uint8_t *payload,
                      uint32_t len);
void packet_reset(packet_rx_t *rx);
/* 1: packet complete, type at buf[2], length at buf[3], payload at buf[4].
 * -1: bad CRC. 0: more to come. */
int packet_feed(packet_rx_t *rx, uint8_t byte);
void pattern_fill(uint8_t *p, uint32_t n, pattern_t pattern, uint16_t *seed);

void put_le16(uint8_t *p, uint32_t v);
void put_le32(uint8_t *p, uint32_t v);
void put_lef32(uint8_t *p, float v);
uint32_t get_le32(const uint8_t *p);
uint32_t sat16(float v);        /* rounded, 0 .. 65535 */

#endif
