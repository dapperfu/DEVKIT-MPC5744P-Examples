/*
 * comms.c - CAN messages (FreeRTOS_HIL_Demo_MPC5744P.dbc) and the UART to
 * the host. Payloads are put together byte by byte, little-endian.
 * Implements: HIL-SRS-009, HIL-SRS-012, HIL-SRS-013, HIL-SRS-014
 */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "board_config.h"
#include "pit.h"
#include "flexcan.h"
#include "linflexd.h"
#include "packet.h"
#include "etimer.h"
#include "flexpwm.h"
#include "calibration.h"
#include "hil_manager.h"
#include "comms.h"
#include "tasks_cfg.h"
#include "xcp_port.h"

static const uint16_t rx_ids[CAN_BUSES][4] = {
    { ID_TEST_REQ, ID_GATE_REQ, ID_HIL_CMD, ID_XCP_CRO },
    { ID_TEST_REQ, ID_GATE_REQ, 0U, 0U },
};
static uint32_t rate[CAN_BUSES];

static void can_apply(uint32_t bus, uint32_t kbps)
{
    if (can_rate_ok(kbps) == 0) {
        HIL_CommRejected++;
    } else if (kbps != rate[bus]) {
        rate[bus] = kbps;
        (void)can_start(bus, kbps, rx_ids[bus]);
    } else {
        /* as it is */
    }
}

int comms_uart_apply(uint32_t port)
{
    if (uart_config(port, UART_Baud[port], UART_Parity[port], UART_StopBits[port]) != 0) {
        HIL_CommRejected++;
        return -1;
    }
    return 0;
}

void comms_apply(void)
{
    can_apply(0U, CAN0_BitRate_kbps);
    can_apply(1U, CAN1_BitRate_kbps);
    (void)comms_uart_apply(0U);
    (void)comms_uart_apply(1U);
}

int comms_init(void)
{
    if (can_init() != 0) {
        return -1;
    }
    comms_apply();
    return 0;
}

void can_rx_task(void *arg)
{
    can_frame_t f;
    uint8_t d[8];

    (void)arg;
    for (;;) {
        uint32_t i;

        if (can_receive(&f, portMAX_DELAY) != 0) {
            continue;
        }
        switch (f.id) {
        case ID_XCP_CRO:
            xcp_port_rx(&f);
            break;
        case ID_TEST_REQ:                   /* answer: every bit inverted */
            for (i = 0U; i < 8U; i++) {
                d[i] = (uint8_t)~f.data[i];
            }
            (void)can_send(f.bus, CAN_TX_GENERAL, ID_TEST_RES, d, f.dlc);
            break;
        case ID_GATE_REQ:                   /* out on the other bus */
            (void)can_send(f.bus ^ 1U, CAN_TX_GENERAL, ID_GATE_RES, f.data, f.dlc);
            break;
        case ID_HIL_CMD:                    /* command, sequence, 0, 0, mask */
            memset(d, 0, sizeof d);
            d[0] = f.data[0];
            d[1] = f.data[1];
            d[2] = (uint8_t)hil_request(f.data[0], get_le32(&f.data[4]));
            d[3] = HIL_State;
            (void)can_send(0U, CAN_TX_GENERAL, ID_HIL_ACK, d, 8U);
            break;
        default:
            break;
        }
    }
}

static void broadcast(uint32_t id, const uint8_t *d, uint8_t dlc)
{
    if (CAN0_StatusEnable != 0U) {
        (void)can_send(0U, CAN_TX_GENERAL, id, d, dlc);
    }
    if (CAN1_StatusEnable != 0U) {
        (void)can_send(1U, CAN_TX_GENERAL, id, d, dlc);
    }
}

static void send_waves(void)
{
    static const uint16_t id[3] = { ID_WAVE_SINE, ID_WAVE_SQUARE, ID_WAVE_SAW };
    uint8_t d[3][8];
    uint32_t seq;
    uint32_t i;

    taskENTER_CRITICAL();                   /* one instant, three frames */
    put_lef32(d[0], Wave_Sine_Value);
    put_lef32(d[1], Wave_Square_Value);
    put_lef32(d[2], Wave_Saw_Value);
    seq = Wave_Sequence;
    Wave_Sequence = (uint16_t)(seq + 1U);
    for (i = 0U; i < 3U; i++) {
        put_le16(&d[i][4], seq);
        put_le16(&d[i][6], Wave_Time_ms);
    }
    taskEXIT_CRITICAL();
    for (i = 0U; i < 3U; i++) {
        if (CAN0_WaveEnable != 0U) {
            (void)can_send(0U, CAN_TX_GENERAL, id[i], d[i], 8U);
        }
        if (CAN1_WaveEnable != 0U) {
            (void)can_send(1U, CAN_TX_GENERAL, id[i], d[i], 8U);
        }
    }
}

static uint8_t sat8(uint32_t v)
{
    return (uint8_t)((v > 255U) ? 255U : v);
}

static void send_100ms(uint32_t part)
{
    uint8_t d[8];
    uint32_t i;

    memset(d, 0, sizeof d);
    switch (part) {
    case 0U:
        d[0] = Heartbeat;
        broadcast(ID_HEARTBEAT, d, 1U);
        d[0] = HIL_State;
        d[1] = HIL_CurrentTest;
        d[2] = sat8(HIL_TestPassedCount);
        d[3] = sat8(HIL_TestFailedCount);
        put_le32(&d[4], HIL_TestStatusMask);
        broadcast(ID_STATUS, d, 8U);
        break;
    case 1U:
        d[0] = (uint8_t)GPIO_CommandedMask;
        d[1] = (uint8_t)GPIO_MeasuredMask;
        for (i = 0U; i < 3U; i++) {
            put_le16(&d[2U + (2U * i)], (uint32_t)GPIO_InterruptCount[i]);
        }
        broadcast(ID_GPIO, d, 8U);
        break;
    case 2U:
    case 3U:
    case 4U:
        for (i = 2U * (part - 2U); i < (2U * (part - 1U)); i++) {
            put_lef32(d, ETIMER_MeasuredFrequency_Hz[i]);
            put_le16(&d[4], sat16(ETIMER_MeasuredDuty_pct[i] * 100.0f));
            put_le16(&d[6], sat16(PWM_CommandedDuty_pct[i] * 100.0f));
            broadcast(ID_PWM0 + i, d, 8U);
        }
        break;
    case 5U:
        for (i = 0U; i < 3U; i++) {
            put_le16(&d[2U * i], ADC0_Raw[i]);
        }
        put_le16(&d[6], sat16(HIL_GroundVoltage_V * 1000.0f));
        broadcast(ID_ADC0, d, 8U);
        for (i = 0U; i < 3U; i++) {
            put_le16(&d[2U * i], ADC1_Raw[i]);
        }
        put_le16(&d[6], sat16(ADC_Potentiometer_V * 1000.0f));
        broadcast(ID_ADC1, d, 8U);
        break;
    case 6U:
        put_lef32(d, ADC_Potentiometer_V);
        put_lef32(&d[4], MODEL_Lpf_V);
        broadcast(ID_POT, d, 8U);
        put_le16(d, UART_PacketCount[0] + UART_PacketCount[1]);
        put_le16(&d[2], UART_CRCErrorCount[0] + UART_CRCErrorCount[1]);
        put_le16(&d[4], UART_LoopbackLatency_us[1]);
        put_le16(&d[6], UART_TimeoutCount);
        broadcast(ID_UART, d, 8U);
        break;
    default:
        break;
    }
}

static void send_1s(void)
{
    uint8_t d[8];
    uint32_t i;
    uint32_t low = 100U;
    uint32_t over = 0U;

    for (i = 0U; i < 12U; i++) {
        low = (RTOS_StackFree_pct[i] < low) ? RTOS_StackFree_pct[i] : low;
    }
    for (i = 0U; i < 6U; i++) {
        over += ETIMER_OverrunCount[i];
    }
    put_le16(d, sat16(RTOS_CPU_Load_pct * 100.0f));
    put_le16(&d[2], low);
    put_le16(&d[4], RTOS_OverrunCount);
    put_le16(&d[6], RTOS_TickIrqRate_Hz);
    broadcast(ID_RTOS, d, 8U);

    d[0] = sat8(CAN_DroppedCount[0]);
    d[1] = sat8(CAN_DroppedCount[1]);
    d[2] = sat8(CAN_BusOffCount[0]);
    d[3] = sat8(CAN_BusOffCount[1]);
    d[4] = sat8(PWM_FaultCount[0] + PWM_FaultCount[1] + PWM_FaultCount[2]);
    d[5] = sat8(over);
    d[6] = sat8(UART_CRCErrorCount[0] + UART_CRCErrorCount[1]);
    d[7] = sat8(SENT_CRCErrorCount[0] + SENT_CRCErrorCount[1] + SENT_CRCErrorCount[2]);
    broadcast(ID_ERRORS, d, 8U);
}

/* The slower messages take turns, so no step sends more than five frames */
void can_tx_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    uint32_t n = 0U;

    (void)arg;
    for (;;) {
        send_waves();
        if ((n % 10U) == 0U) {
            Heartbeat = (uint8_t)(Heartbeat + 1U);
        }
        send_100ms(n % 10U);
        if ((n % 100U) == 7U) {
            send_1s();
        }
        n++;
        task_wait(&wake, 10U);
    }
}

/* Echoes the packets of the host on port 0 */
void uart_task(void *arg)
{
    packet_rx_t rx;
    uint8_t out[PKT_MAX];
    uint32_t t0 = 0U;

    (void)arg;
    packet_reset(&rx);
    uart_notify(0U, xTaskGetCurrentTaskHandle());
    for (;;) {
        int c;

        if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(200U)) == 0U) {
            packet_reset(&rx);              /* half a packet, and silence */
        }
        while ((c = uart_getc(0U)) >= 0) {
            int r;

            if (rx.n == 0U) {
                t0 = stm_now();
            }
            r = packet_feed(&rx, (uint8_t)c);
            if (r < 0) {
                UART_CRCErrorCount[0]++;
            } else if (r > 0) {
                uint8_t type = rx.buf[2];
                uint32_t n = 0U;

                UART_PacketCount[0]++;
                if (type == PKT_ECHO) {
                    n = packet_build(out, PKT_ECHO | 0x80U, &rx.buf[4], rx.buf[3]);
                } else if (type == PKT_STATUS) {
                    uint8_t d[12];

                    d[0] = HIL_State;
                    d[1] = HIL_Armed;
                    d[2] = sat8(HIL_TestPassedCount);
                    d[3] = sat8(HIL_TestFailedCount);
                    put_le32(&d[4], HIL_TestStatusMask);
                    put_le32(&d[8], HIL_TestDoneMask);
                    n = packet_build(out, PKT_STATUS | 0x80U, d, sizeof d);
                } else {
                    /* not a request */
                }
                (void)uart_write(0U, out, n);
                UART_LoopbackLatency_us[0] = (stm_now() - t0) / STM_PER_US;
            } else {
                /* more to come */
            }
        }
    }
}
