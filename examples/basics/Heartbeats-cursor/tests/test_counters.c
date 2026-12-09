/*
 * test_counters.c - unsigned rollover of the four heartbeat steps.
 *
 * Verifies: HB-CNT-002
 */
#include <stdio.h>

#include "heartbeats.h"

static int failed;

static void expect_u32(const char *name, uint32_t got, uint32_t want)
{
    if (got != want) {
        printf("FAIL %s got %lu want %lu\n", name,
               (unsigned long)got, (unsigned long)want);
        failed = 1;
    }
}

static void expect_u16(const char *name, uint16_t got, uint16_t want)
{
    expect_u32(name, got, want);
}

static void expect_u8(const char *name, uint8_t got, uint8_t want)
{
    expect_u32(name, got, want);
}

int main(void)
{
    expect_u8("u8 inc 254", heartbeat_step_u8_inc(254U), 255U);
    expect_u8("u8 inc 255", heartbeat_step_u8_inc(255U), 0U);
    expect_u8("u8 dec 1", heartbeat_step_u8_dec(1U), 0U);
    expect_u8("u8 dec 0", heartbeat_step_u8_dec(0U), 255U);
    expect_u16("u16 65534", heartbeat_step_u16(65534U), 65535U);
    expect_u16("u16 65535", heartbeat_step_u16(65535U), 0U);
    expect_u32("u32 max-1", heartbeat_step_u32(4294967294UL), 4294967295UL);
    expect_u32("u32 max", heartbeat_step_u32(4294967295UL), 0U);
    expect_u32("u32 0", heartbeat_step_u32(0U), 1U);

    if (failed == 0) {
        printf("PASS counter rollover\n");
    }
    return failed;
}
