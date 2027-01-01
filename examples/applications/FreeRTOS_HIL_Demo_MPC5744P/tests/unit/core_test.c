/* core_test.c - the modules without registers, on the host.
 * Built and run by test_core.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pwm_math.h"
#include "capture_math.h"
#include "sent_frame.h"
#include "waveform.h"
#include "packet.h"
#include "models.h"
#include "daq_budget.h"

static int failed;

#define CHECK(x) do { if (!(x)) { failed++; printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)
#define NEAR(a, b, e) CHECK(fabs((double)(a) - (double)(b)) <= (e))

#define PI 3.14159265358979323846

static void pwm(void)                   /* HIL-SRS-001, -002 */
{
    static const float hz[] = { 100.0f, 999.0f, 2000.0f, 7777.0f, 20000.0f };
    unsigned i;
    int d;

    for (i = 0; i < sizeof hz / sizeof hz[0]; i++) {
        pwm_base_t b = pwm_base(160000000U, hz[i]);

        CHECK(b.period <= PWM_PERIOD_MAX && b.prsc <= 7);
        NEAR(pwm_base_hz(160000000U, b) / hz[i], 1.0, 0.0005);
        for (d = 5; d <= 95; d += 5) {
            NEAR(pwm_edge_duty(b.period, pwm_edge(b.period, (float)d, 0.0f)), d, 0.05);
            NEAR(pwm_edge_duty(b.period, pwm_edge(b.period, (float)d, 300.0f)), d, 0.05);
        }
        CHECK(pwm_edge_duty(b.period, pwm_edge(b.period, 0.0f, 0.0f)) == 0.0f);
        CHECK(pwm_edge_duty(b.period, pwm_edge(b.period, 100.0f, 0.0f)) == 100.0f);
    }
}

static void capture(void)               /* HIL-SRS-003 */
{
    static const float hz[] = { 100.0f, 2000.0f, 20000.0f };
    capture_t c;
    unsigned i;

    for (i = 0; i < 3; i++) {
        uint8_t prsc = capture_range(160000000U, hz[i]);
        double period = 160e6 / hz[i] / (1 << prsc);
        uint16_t r = 65000;             /* the counter wraps in between */

        CHECK(period <= CAPTURE_PERIOD_MAX);
        CHECK(capture_eval(160000000U, prsc, r, (uint16_t)(r + 0.25 * period),
                           (uint16_t)(r + period), &c) == 0);
        NEAR(c.freq_hz / hz[i], 1.0, 0.001);
        NEAR(c.duty_pct, 25.0, 0.05);
        NEAR((c.high_ns + c.low_ns) * 1e-9 * hz[i], 1.0, 0.001);
    }
    CHECK(capture_eval(160000000U, 0, 100, 300, 200, &c) != 0);
}

static void sent(void)                  /* HIL-SRS-015 */
{
    uint16_t p[SENT_PULSES], q[SENT_PULSES];
    unsigned crc = 5, i;
    uint32_t data = 0x123456;

    /* SAE J2716: polynomial x4+x3+x2+1, seed 5, four zero bits appended */
    for (i = 0; i < 28; i++) {
        unsigned bit = i < 24 ? (data >> (23 - i)) & 1 : 0;
        unsigned top = crc >> 3;

        crc = ((crc << 1) | bit) & 15;
        if (top) {
            crc ^= 0xD;
        }
    }
    CHECK(sent_crc4(data) == crc);
    sent_encode(0, data, 0, 100, p);
    CHECK(p[0] == SENT_CAL_TICKS && p[1] == 12 && p[9] == 100);
    for (i = 0; i < SENT_NIBBLES; i++) {
        CHECK(p[2 + i] == 12 + ((data >> (20 - 4 * i)) & 15));
    }
    CHECK(p[8] == 12 + crc);
    sent_encode(0, data, 1, 100, q);
    CHECK(q[8] != p[8] && q[8] >= 12 && q[8] <= 27);
}

static void wave(void)                  /* HIL-SRS-008 */
{
    wave_osc_t o;
    int i, n = 0;
    float last = 0.0f;

    for (i = 0; i < 1000; i++) {
        NEAR(wave_sin(i / 1000.0f), sin(2 * PI * i / 1000), 2e-4);
    }
    CHECK(wave_square(0.2f, 25.0f) == 1.0f && wave_square(0.3f, 25.0f) == -1.0f);
    NEAR(wave_saw(0.0f, 0), -1.0, 1e-6);
    NEAR(wave_saw(0.75f, 0), 0.5, 1e-6);
    NEAR(wave_saw(0.75f, 1), -0.5, 1e-6);
    NEAR(wave_to_duty(1.0f), 90.0, 1e-4);
    CHECK(wave_to_duty(9.0f) == 100.0f && wave_to_duty(-9.0f) == 0.0f);
    NEAR(wave_phase(0.9f, 90.0f), 0.15, 1e-5);
    NEAR(wave_phase(0.1f, -90.0f), 0.85, 1e-5);

    /* An hour at 1 Hz: as many turns as seconds, give or take the last */
    wave_reset(&o);
    for (i = 0; i < 3600000; i++) {
        float p = wave_advance(&o, 1.0f, 1000.0f);

        CHECK(p >= 0.0f && p < 1.0f);
        n += p < last;
        last = p;
    }
    CHECK(n == 3599 || n == 3600);
}

static void packets(void)               /* HIL-SRS-009, -014 */
{
    uint8_t out[PKT_MAX], b[8];
    uint8_t data[PKT_PAYLOAD];
    packet_rx_t rx;
    uint16_t seed = 1;
    uint32_t n, i, len;
    int r = 0;

    CHECK(crc16((const uint8_t *)"123456789", 9) == 0x29B1);
    for (len = 0; len <= PKT_PAYLOAD; len += 16) {
        pattern_fill(data, len, PAT_PRBS, &seed);
        n = packet_build(out, PKT_ECHO, data, len);
        CHECK(n == len + PKT_OVERHEAD);
        packet_reset(&rx);
        CHECK(packet_feed(&rx, 0x17) == 0 && packet_feed(&rx, 0xA5) == 0);  /* noise */
        for (i = 0; i < n; i++) {
            r = packet_feed(&rx, out[i]);
            CHECK(i + 1 == n || r == 0);
        }
        CHECK(r == 1 && rx.buf[2] == PKT_ECHO && rx.buf[3] == len &&
              memcmp(&rx.buf[4], data, len) == 0);
        out[n - 1] ^= 4;
        packet_reset(&rx);
        for (i = 0; i < n; i++) {
            r = packet_feed(&rx, out[i]);
        }
        CHECK(r == -1);
    }
    put_lef32(b, 1.0f);
    CHECK(b[0] == 0 && b[1] == 0 && b[2] == 0x80 && b[3] == 0x3F);
    put_le16(b, 0x1234);
    CHECK(b[0] == 0x34 && b[1] == 0x12);
    put_le32(b, 0x12345678);
    CHECK(b[0] == 0x78 && get_le32(b) == 0x12345678);
    CHECK(sat16(-3.0f) == 0 && sat16(1e9f) == 65535 && sat16(2.6f) == 3);
}

static double butter_gain(double hz)
{
    butter_t f;
    double top = 0;
    int i;

    memset(&f, 0, sizeof f);
    for (i = 0; i < 2000; i++) {
        double y = butter_step(&f, (float)sin(2 * PI * hz * i / 100));

        if (i >= 1000 && fabs(y) > top) {
            top = fabs(y);
        }
    }
    return top;
}

static void models(void)                /* HIL-SRS-020 */
{
    static dft_t d;
    static rms_t r;
    observer_t o = { 0 };
    pid_state_t pid = { 0 };
    float y = 0.0f, rms = 0.0f, a, v = 0.0f;
    int i;

    for (i = 0; i < 1000; i++) {
        y = lpf_step(&y, 1.0f, 0.001f, 10.0f);
    }
    NEAR(y, 1.0, 1e-3);
    NEAR(butter_gain(1.0), 1.0, 0.01);
    NEAR(butter_gain(5.0), sqrt(0.5), 0.01);
    CHECK(butter_gain(20.0) < 0.003);
    for (i = 0; i < 64; i++) {
        rms = rms_step(&r, 2.0f * (float)sin(2 * PI * i / 64));
    }
    NEAR(rms, sqrt(2.0), 1e-3);
    for (i = 0; i < 128; i++) {
        dft_put(&d, 1.0f + 0.5f * (float)sin(2 * PI * 9 * i / 128));
    }
    CHECK(dft_peak(&d, &a) == 9);
    NEAR(a, 0.5, 1e-3);
    NEAR(pid_step(&pid, 1.0f, 2.0f, 0.0f, 0.0f, 0.01f), 2.0, 1e-6);
    for (i = 0; i < 3000; i++) {        /* plant with an offset of 0.2 V */
        v += (1.0f + 0.2f - v) * (1.0f - (float)exp(-1.0));
        observer_step(&o, 1.0f, v, 0.01f, 0.01f);
    }
    NEAR(o.v, 1.2, 0.01);
    NEAR(o.d, 0.2, 0.01);
}

static int budget_list(daq_budget_t *b, uint8_t odts, uint8_t event, uint32_t limit)
{
    const uint8_t alloc[5] = { 0xD4, 0, 0, 0, odts };
    const uint8_t mode[8] = { 0xE0, 0, 0, 0, 0, event, 1, 0 };
    const uint8_t start[4] = { 0xDE, 1, 0, 0 };

    return daq_budget_check(b, (const uint8_t[]) { 0xD6 }, 1, limit) |
           daq_budget_check(b, alloc, 5, limit) |
           daq_budget_check(b, mode, 8, limit) |
           daq_budget_check(b, start, 4, limit);
}

static void budget(void)                /* HIL-SRS-017 */
{
    static const uint16_t ms[2] = { 1, 100 };
    daq_budget_t b;

    daq_budget_init(&b, ms, 2);
    CHECK(budget_list(&b, 2, 0, 300000) == 0);      /* 2 * 135 kbit/s */
    CHECK(daq_budget_load(&b, 0) == 270000);
    CHECK(budget_list(&b, 3, 0, 300000) != 0);
    CHECK(budget_list(&b, 60, 1, 300000) == 0);     /* 81 kbit/s */
}

int main(void)
{
    pwm();
    capture();
    sent();
    wave();
    packets();
    models();
    budget();
    printf("%d failed\n", failed);
    return failed != 0;
}
