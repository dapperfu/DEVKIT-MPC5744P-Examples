/*
 * test_serialization.c - big-endian payload bytes.
 *
 * Verifies: HB-CAN-006
 */
#include <stdio.h>
#include <string.h>

#include "heartbeats.h"

static int failed;

static void expect_bytes(const char *name, const uint8_t *got,
                         const uint8_t *want, unsigned length)
{
    if (memcmp(got, want, length) != 0) {
        unsigned i;

        printf("FAIL %s\n", name);
        for (i = 0U; i < length; i++) {
            printf("  [%u] got %02X want %02X\n", i, got[i], want[i]);
        }
        failed = 1;
    }
}

int main(void)
{
    uint8_t buf[4];
    const uint8_t u32_want[4] = {0x01U, 0x02U, 0x03U, 0x04U};
    const uint8_t u32_max[4] = {0xFFU, 0xFFU, 0xFFU, 0xFFU};
    const uint8_t u32_zero[4] = {0x00U, 0x00U, 0x00U, 0x00U};
    const uint8_t u16_want[2] = {0x12U, 0x34U};
    const uint8_t u16_max[2] = {0xFFU, 0xFFU};
    const uint8_t u8_want[1] = {0xABU};
    const uint8_t u8_zero[1] = {0x00U};

    memset(buf, 0xA5, sizeof(buf));
    heartbeat_store_u32(buf, 0x01020304UL);
    expect_bytes("u32 0x01020304", buf, u32_want, 4U);

    heartbeat_store_u32(buf, 0xFFFFFFFFUL);
    expect_bytes("u32 max", buf, u32_max, 4U);

    heartbeat_store_u32(buf, 0U);
    expect_bytes("u32 zero", buf, u32_zero, 4U);

    memset(buf, 0xA5, sizeof(buf));
    heartbeat_store_u16(buf, 0x1234U);
    expect_bytes("u16 0x1234", buf, u16_want, 2U);
    heartbeat_store_u16(buf, 0xFFFFU);
    expect_bytes("u16 max", buf, u16_max, 2U);

    memset(buf, 0xA5, sizeof(buf));
    heartbeat_store_u8(buf, 0xABU);
    expect_bytes("u8 0xAB", buf, u8_want, 1U);
    heartbeat_store_u8(buf, 0U);
    expect_bytes("u8 zero", buf, u8_zero, 1U);

    if (failed == 0) {
        printf("PASS serialization\n");
    }
    return failed;
}
