/*
 * test_serialization.c - host unit test of the big-endian payloads: byte
 * order, lengths, zero padding, identifiers and DLCs of the four messages.
 *
 * The host is usually little-endian, the MPC5744P big-endian: the payload
 * must be the same on both, since it is built with shifts only.
 *
 * Verifies: HB-CAN-002, HB-CAN-003, HB-CAN-004, HB-CAN-005, HB-CAN-006,
 *           HB-CAN-007, HB-CAN-008
 */
#include <stdint.h>

#include "heartbeats.h"
#include "hbtest.h"

const volatile hb_initial_values_t heartbeat_initial_values = { 0UL, 0U, 0U, 255U };

static void test_put_be(void)
{
    uint8_t b[4] = { 0xAAU, 0xAAU, 0xAAU, 0xAAU };

    hb_put_be(0x12345678UL, 4U, b);
    CHECK_EQ(b[0], 0x12U);
    CHECK_EQ(b[1], 0x34U);
    CHECK_EQ(b[2], 0x56U);
    CHECK_EQ(b[3], 0x78U);

    b[2] = 0xAAU;
    b[3] = 0xAAU;
    hb_put_be(0xBEEFUL, 2U, b);
    CHECK_EQ(b[0], 0xBEU);
    CHECK_EQ(b[1], 0xEFU);
    CHECK_EQ(b[2], 0xAAU);                   /* not written beyond len */

    hb_put_be(0x1FFUL, 1U, b);
    CHECK_EQ(b[0], 0xFFU);                   /* low byte only */
}

static void test_round_trip(void)
{
    static const uint32_t values[] = {
        0UL, 1UL, 0xFFUL, 0x100UL, 0xFFFFUL, 0x10000UL, 0x7FFFFFFFUL,
        0x80000000UL, 0xFFFFFFFEUL, 0xFFFFFFFFUL
    };
    uint8_t b[4];
    unsigned i;

    for (i = 0U; i < sizeof values / sizeof values[0]; i++) {
        hb_put_be(values[i], 4U, b);
        CHECK_EQ(hb_get_be(b, 4U), values[i]);
        hb_put_be(values[i], 2U, b);
        CHECK_EQ(hb_get_be(b, 2U), values[i] & 0xFFFFUL);
    }
}

/* The frames as candump shows them in the specification */
static void test_frames(void)
{
    hb_frame_t f;
    unsigned i;

    hb_frame_make(&f, HB_MSG_U32_INC, HB_U32_INC_CAN_ID, HB_U32_INC_DLC, 1UL, 7UL);
    CHECK_EQ(f.id, 0x101U);
    CHECK_EQ(f.dlc, 4U);
    CHECK_EQ(f.msg, HB_MSG_U32_INC);
    CHECK_EQ(f.release_ts, 7UL);
    CHECK_EQ(f.data[0], 0x00U);              /* 101 [4] 00 00 00 01 */
    CHECK_EQ(f.data[3], 0x01U);
    for (i = 4U; i < HB_MAX_DLC; i++) {
        CHECK_EQ(f.data[i], 0U);             /* padding */
    }

    hb_frame_make(&f, HB_MSG_U16_INC, HB_U16_INC_CAN_ID, HB_U16_INC_DLC, 0x0102UL, 0UL);
    CHECK_EQ(f.id, 0x102U);
    CHECK_EQ(f.dlc, 2U);
    CHECK_EQ(f.data[0], 0x01U);              /* 102 [2] 01 02 */
    CHECK_EQ(f.data[1], 0x02U);
    CHECK_EQ(f.data[2], 0x00U);

    hb_frame_make(&f, HB_MSG_U8_INC, HB_U8_INC_CAN_ID, HB_U8_INC_DLC, 1UL, 0UL);
    CHECK_EQ(f.id, 0x104U);
    CHECK_EQ(f.dlc, 1U);
    CHECK_EQ(f.data[0], 0x01U);              /* 104 [1] 01 */
    CHECK_EQ(f.data[1], 0x00U);

    hb_frame_make(&f, HB_MSG_U8_DEC, HB_U8_DEC_CAN_ID, HB_U8_DEC_DLC, 0xFEUL, 0UL);
    CHECK_EQ(f.id, 0x105U);
    CHECK_EQ(f.data[0], 0xFEU);              /* 105 [1] FE */

    hb_frame_make(&f, HB_MSG_U8_DEC, 0xFFFFU, 1U, 0UL, 0UL);
    CHECK_EQ(f.id, 0x7FFU);                  /* 11 bits only */
}

/* A faster message has a lower identifier (HB-CAN-007); the four rates
 * add up to 111.5 frames/s, 6690 per minute (HB-CAN-008). */
static void test_message_set(void)
{
    CHECK(HB_U32_INC_CAN_ID < HB_U16_INC_CAN_ID);
    CHECK(HB_U16_INC_CAN_ID < HB_U8_INC_CAN_ID);
    CHECK(HB_U8_INC_CAN_ID < HB_U8_DEC_CAN_ID);
    CHECK_EQ(60000UL / HB_U32_INC_PERIOD_MS + 60000UL / HB_U16_INC_PERIOD_MS +
             60000UL / HB_U8_INC_PERIOD_MS + 60000UL / HB_U8_DEC_PERIOD_MS, 6690UL);
    CHECK_EQ(sizeof(hb_diag_t) % 4U, 0U);   /* words only (heartbeats.h) */
}

int main(void)
{
    test_put_be();
    test_round_trip();
    test_frames();
    test_message_set();
    return hbtest_report("test_serialization");
}
