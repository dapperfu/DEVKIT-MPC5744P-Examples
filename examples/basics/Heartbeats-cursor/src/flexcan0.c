/*
 * flexcan0.c - FlexCAN_0, classical CAN, 500 kbit/s, standard identifiers.
 *
 * Clock, bit timing and PB0/PB1 mux follow the board examples. CTRL1 is the
 * same 0x04DB0086 word: 40 MHz oscillator, prescaler 5, 16 time quanta,
 * 500 kbit/s (MPC5744PRM Rev. 6, chapter 45). LBUF stays 0 so the mailbox
 * with the lowest identifier is sent first. AEN is set so a mailbox can be
 * aborted by writing CODE 0x9.
 *
 * PB0 is CAN0_TX and PB1 is CAN0_RX (Rev E1 J6, PowerSBC). Rev E needs 12 V
 * before that transceiver drives the connector. There is no Rev B standby
 * pin in this repository.
 *
 * Vectors 520, 521 and 522 are Table 7-20. The transmit task is the only
 * caller of flexcan0_submit().
 *
 * Implements: HB-CAN-001, HB-CAN-007, HB-BRD-001, HB-TX-001, HB-TX-003, HB-TX-004
 */
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#include "derivative.h"
#include "project.h"
#include "flexcan0.h"
#include "heartbeats.h"

#define MB_TX_INACTIVE   0x8U
#define MB_TX_ABORT      0x9U
#define MB_TX_DATA       0xCU
#define MB_CODE(cs)      (((cs) >> 24) & 0xFU)
#define MB_CS(code, dlc) (((uint32_t)(code) << 24) | ((uint32_t)(dlc) << 16))
#define MB_ID_STD(id)    (((uint32_t)(id) & 0x7FFU) << 18)

#define FLEXCAN0_ERR_VECTOR    520U
#define FLEXCAN0_BOFF_VECTOR   521U
#define FLEXCAN0_TX_VECTOR     522U
#define FLEXCAN0_IRQ_PRIORITY  8U

/* 500 kbit/s at 40 MHz, 16 time quanta. LBUF (bit 4) is already clear. */
#define FLEXCAN0_CTRL1_500K    0x04DB0086UL
/* AEN (bit 12) plus MAXMB = 63. Leaves freeze. */
#define FLEXCAN0_MCR_RUN       0x0000103FUL
#define FLEXCAN0_ESR_ERRINT    0x00000002UL
#define FLEXCAN0_ESR_BOFFINT   0x00000004UL

static StaticSemaphore_t heartbeat_tx_sem;
static SemaphoreHandle_t tx_sem;

/* A mailbox whose interrupt is still pending is not free: taking it would
 * clear the flag, and FlexCAN0_TxISR would never count the frame or give
 * tx_sem back. */
static int find_free_mb(void)
{
    uint8_t mb;
    uint32_t pending = CAN_0.IFLAG1.R;

    for (mb = 0U; mb < HEARTBEAT_TX_MAILBOXES; mb++) {
        if (((pending & (1UL << mb)) == 0U) &&
            (MB_CODE(CAN_0.MB[mb].CS.R) != MB_TX_DATA)) {
            return (int)mb;
        }
    }
    return -1;
}

static void note_mailbox(uint8_t mb, int aborted)
{
    uint16_t id = (uint16_t)((CAN_0.MB[mb].ID.R >> 18) & 0x7FFU);
    unsigned msg = heartbeat_message_index(id);

    if (msg >= HEARTBEAT_MSG_COUNT) {
        return;
    }
    if (aborted != 0) {
        heartbeat_diag.msg[msg].aborted++;
    } else {
        heartbeat_diag.msg[msg].sent++;
    }
}

static void abort_busy(void)
{
    uint8_t mb;

    taskENTER_CRITICAL();
    for (mb = 0U; mb < HEARTBEAT_TX_MAILBOXES; mb++) {
        if (MB_CODE(CAN_0.MB[mb].CS.R) == MB_TX_DATA) {
            note_mailbox(mb, 1);
            CAN_0.MB[mb].CS.R = MB_CS(MB_TX_ABORT, 0U);
        }
    }
    taskEXIT_CRITICAL();
}

void flexcan0_init(void)
{
    uint8_t mb;

    tx_sem = xSemaphoreCreateCountingStatic(HEARTBEAT_TX_MAILBOXES,
                                             HEARTBEAT_TX_MAILBOXES,
                                             &heartbeat_tx_sem);
    configASSERT(tx_sem != NULL);

    CAN_0.MCR.B.MDIS = 1;
    CAN_0.CTRL1.B.CLKSRC = 0;
    CAN_0.MCR.B.MDIS = 0;
    while (CAN_0.MCR.B.FRZACK == 0U) {
    }

    CAN_0.CTRL1.R = FLEXCAN0_CTRL1_500K;
    CAN_0.CTRL1.B.LBUF = 0;
    CAN_0.CTRL1.B.ERRMSK = 1;
    CAN_0.CTRL1.B.BOFFMSK = 1;

    for (mb = 0U; mb < 64U; mb++) {
        CAN_0.MB[mb].CS.R = 0U;
    }
    for (mb = 0U; mb < HEARTBEAT_TX_MAILBOXES; mb++) {
        CAN_0.MB[mb].CS.R = MB_CS(MB_TX_INACTIVE, 0U);
    }

    SIUL2.MSCR[PB0].B.SSS = 1;
    SIUL2.MSCR[PB0].B.OBE = 1;
    SIUL2.MSCR[PB0].B.SRC = 3;
    SIUL2.MSCR[PB1].B.IBE = 1;
    SIUL2.IMCR[32].B.SSS = 2;

    CAN_0.IMASK1.R = (1UL << HEARTBEAT_TX_MAILBOXES) - 1UL;
    INTC_0.PSR[FLEXCAN0_ERR_VECTOR].R = (uint16_t)(0x8000U | FLEXCAN0_IRQ_PRIORITY);
    INTC_0.PSR[FLEXCAN0_BOFF_VECTOR].R = (uint16_t)(0x8000U | FLEXCAN0_IRQ_PRIORITY);
    INTC_0.PSR[FLEXCAN0_TX_VECTOR].R = (uint16_t)(0x8000U | FLEXCAN0_IRQ_PRIORITY);

    CAN_0.MCR.R = FLEXCAN0_MCR_RUN;
    while ((CAN_0.MCR.B.FRZACK != 0U) && (CAN_0.MCR.B.NOTRDY != 0U)) {
    }
}

int flexcan0_submit(const heartbeat_frame_t *frame)
{
    int mb;
    uint8_t i;
    uint8_t dlc;

    if (xSemaphoreTake(tx_sem, pdMS_TO_TICKS(HEARTBEAT_TX_TIMEOUT_MS)) != pdPASS) {
        abort_busy();
        return -1;
    }

    dlc = frame->dlc;
    if (dlc > 4U) {
        dlc = 4U;
    }

    taskENTER_CRITICAL();
    mb = find_free_mb();
    if (mb < 0) {
        taskEXIT_CRITICAL();
        (void)xSemaphoreGive(tx_sem);
        abort_busy();
        return -1;
    }

    CAN_0.IFLAG1.R = 1UL << (uint8_t)mb;
    CAN_0.MB[mb].ID.R = MB_ID_STD(frame->id);
    for (i = 0U; i < 4U; i++) {
        CAN_0.MB[mb].DATA.B[i] = (i < dlc) ? frame->data[i] : 0U;
    }
    CAN_0.MB[mb].CS.R = MB_CS(MB_TX_DATA, dlc);
    taskEXIT_CRITICAL();

    {
        unsigned msg = heartbeat_message_index(frame->id);

        if (msg < HEARTBEAT_MSG_COUNT) {
            heartbeat_diag.msg[msg].submitted++;
        }
        if (frame->queued_stamp != 0U) {
            heartbeat_note_latency(msg, frame->queued_stamp - heartbeat_pit_now());
        }
    }
    return 0;
}

void FlexCAN0_TxISR(void)
{
    BaseType_t woken = pdFALSE;
    uint32_t flags = CAN_0.IFLAG1.R & 0x0FU;
    uint8_t mb;

    for (mb = 0U; mb < HEARTBEAT_TX_MAILBOXES; mb++) {
        if ((flags & (1UL << mb)) == 0U) {
            continue;
        }
        if (MB_CODE(CAN_0.MB[mb].CS.R) != MB_TX_ABORT) {
            note_mailbox(mb, 0);
        }
        CAN_0.IFLAG1.R = 1UL << mb;
        (void)xSemaphoreGiveFromISR(tx_sem, &woken);
    }
    portYIELD_FROM_ISR(woken);
}

void FlexCAN0_ErrorISR(void)
{
    heartbeat_diag.flexcan_esr1 = CAN_0.ESR1.R;
    heartbeat_diag.flexcan_ecr = CAN_0.ECR.R;
    heartbeat_diag.flexcan_errors++;
    CAN_0.ESR1.R = FLEXCAN0_ESR_ERRINT;
}

void FlexCAN0_BusOffISR(void)
{
    heartbeat_diag.flexcan_esr1 = CAN_0.ESR1.R;
    heartbeat_diag.flexcan_ecr = CAN_0.ECR.R;
    heartbeat_diag.flexcan_busoff++;
    CAN_0.ESR1.R = FLEXCAN0_ESR_BOFFINT;
}
