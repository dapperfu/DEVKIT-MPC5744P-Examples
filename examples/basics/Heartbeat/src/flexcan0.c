/*
 * flexcan0.c - FlexCAN_0 for the Heartbeat example: 500 kbit/s classical
 * CAN, standard identifiers, mailboxes 0..3 transmit, interrupt driven.
 *
 * Implements: HB-CAN-001, HB-CAN-007, HB-TX-003, HB-TX-004, HB-TX-005,
 *             HB-BRD-001
 *
 * MPC5744PRM Rev. 6, Chapter 45 CAN (FlexCAN):
 *   45.3.2  Module Configuration Register (CAN_MCR), p. 1318
 *   45.3.3  Control 1 register (CAN_CTRL1), p. 1323
 *   45.3.8  Error Counter (CAN_ECR), p. 1329
 *   45.3.9  Error and Status 1 register (CAN_ESR1), p. 1331
 *   45.3.11 Interrupt Masks 1 register (CAN_IMASK1), p. 1335
 *   45.3.13 Interrupt Flags 1 register (CAN_IFLAG1), p. 1337
 *   45.3.28 Message buffer structure, p. 1357
 *   45.4.1  Transmit process, p. 1366; 45.4.2 Arbitration process, p. 1367
 *   45.4.6.2 Mailbox inactivation, p. 1380
 *   45.4.8.4 Protocol timing, p. 1385
 *   45.4.10.1 Freeze mode, p. 1391
 *   45.5.1  FlexCAN initialization sequence, p. 1399
 * Pads: 16.2.11 SIUL2_MSCRn, p. 497; 16.2.12 SIUL2_IMCRn, p. 500.
 * Interrupts: 7.4.6.2 Interrupt vector assignments, p. 193 (520..522);
 *             21.5.6 INTC_PSRn, p. 608.
 * Board: SCH-29333 Rev. E1 sheet 11, MC33FS6522 SBC CAN transceiver via
 *        J174 (1-2, 3-4 by default).
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "flexcan0.h"
#include "heartbeats.h"

/* CAN_MCR (45.3.2): MDIS bit 0, FRZ bit 1, HALT bit 3, NOTRDY bit 4,
 * FRZACK bit 7, SRXDIS bit 14, MAXMB bits 25..31 */
#define MCR_MDIS        0x80000000UL
#define MCR_FRZ         0x40000000UL
#define MCR_HALT        0x10000000UL
#define MCR_SRXDIS      0x00020000UL
#define MCR_MAXMB(n)    ((uint32_t)(n) & 0x7FUL)

/* CAN_CTRL1 (45.3.3): PRESDIV bits 0..7, RJW 8..9, PSEG1 10..12,
 * PSEG2 13..15, BOFFMSK 16, ERRMSK 17, CLKSRC 18, SMP 24, LBUF 27,
 * PROPSEG 29..31.
 *
 * 40 MHz oscillator clock / (PRESDIV + 1 = 5) = 8 MHz time quanta.
 * One bit = SYNC 1 + PROPSEG 7 + PSEG1 4 + PSEG2 4 = 16 tq = 2 us:
 * 500 kbit/s, sample point 12/16 = 75 %, RJW 4 tq, three samples.
 * The same bit timing as the FlexCAN_MPC5744P and FreeRTOS_XCP_MPC5744P
 * examples (0x04DB0086), with the error and bus-off interrupts enabled.
 * LBUF = 0: the mailbox with the lowest identifier is sent first. */
#define CTRL1_BIT_TIMING  0x04DB0086UL
#define CTRL1_BOFFMSK     0x00008000UL
#define CTRL1_ERRMSK      0x00004000UL
#define CTRL1_CLKSRC      0x00002000UL

#if (CAN_CLOCK_HZ / 5UL / 16UL) != CAN_BIT_RATE
#error "CTRL1_BIT_TIMING does not give CAN_BIT_RATE from CAN_CLOCK_HZ"
#endif

/* CAN_ESR1 (45.3.9): w1c interrupt flags and the fault confinement state */
#define ESR1_ERRINT       0x00000002UL
#define ESR1_BOFFINT      0x00000004UL
#define ESR1_RWRNINT      0x00010000UL
#define ESR1_TWRNINT      0x00020000UL

/* Message buffer word 0 (C/S, 45.3.28): CODE bits 4..7, DLC bits 12..15 */
#define MB_CODE_TX_INACTIVE  0x8UL
#define MB_CODE_TX_DATA      0xCUL
#define MB_CS(code, dlc)     (((uint32_t)(code) << 24) | (((uint32_t)(dlc) & 0xFUL) << 16))
#define MB_CS_CODE(cs)       (((cs) >> 24) & 0xFUL)
/* Word 1 (ID): standard identifier in bits 3..13, PRIO 0 */
#define MB_ID_STD(id)        (((uint32_t)(id) & 0x7FFUL) << 18)

#define MB_COUNT             64U   /* MAXMB + 1: every buffer is cleared */
#define TX_MB_MASK           ((1UL << CAN_TX_MAILBOX_COUNT) - 1UL)

/* INTC vectors and priorities. The port's yield is 1 and its tick 2; the
 * CAN interrupts are above the tick, so a completed frame frees its
 * mailbox without waiting for the tick. Handlers do not nest (portmacro.h)
 * and are short. */
#define CAN0_ERR_VECTOR      520
#define CAN0_BOFF_VECTOR     521
#define CAN0_MB0_3_VECTOR    522
#define CAN0_IRQ_PRIORITY    3U
#define INTC_PSR_CPU0        0x8000U

#if CAN_TX_MAILBOX_COUNT > 4U
#error "Mailboxes beyond MB3 interrupt on another vector"
#endif

/* Board revision. Implements: HB-BRD-001 */
static void can_transceiver_init(void)
{
#if BOARD_REV == 'E'
    /* Rev. E/E1: the CAN transceiver is part of the MC33FS6522 SBC, fed by
     * the 12 V barrel jack only (sheet 11). The SBC leaves its CAN
     * transceiver as its own start-up and debug modes set it; it is not
     * configured over its SPI (PC4..PC7) here, as in the other CAN examples
     * of this repository. Without 12 V the frames get no ACK and stay in
     * their mailboxes: CanTxTask times them out (HB-TX-004). */
#else
    /* Rev. B: a separate transceiver on the board supply, always on. */
#endif
}

void flexcan0_init(void)
{
    uint32_t i;

    /* 45.5.1: select the clock source while disabled, then enable into
     * freeze mode (FRZ and HALT are set out of reset). */
    CAN_0.MCR.R = CAN_0.MCR.R | MCR_MDIS;
    CAN_0.CTRL1.R = 0UL;                      /* CLKSRC = 0: oscillator */
    CAN_0.MCR.R = MCR_FRZ | MCR_HALT | MCR_MAXMB(MB_COUNT - 1U);
    while (CAN_0.MCR.B.FRZACK == 0U) {
        /* Initialisation only: freeze is acknowledged within a few CAN
         * clocks (45.4.10.1); this is not used for timing. */
    }

    CAN_0.CTRL1.R = CTRL1_BIT_TIMING | CTRL1_BOFFMSK | CTRL1_ERRMSK;
    CAN_0.CTRL2.R = 0UL;

    for (i = 0U; i < MB_COUNT; i++) {
        CAN_0.MB[i].CS.R = 0UL;               /* inactive */
        CAN_0.MB[i].ID.R = 0UL;
        CAN_0.MB[i].DATA.W[0] = 0UL;
        CAN_0.MB[i].DATA.W[1] = 0UL;
    }
    for (i = 0U; i < CAN_TX_MAILBOX_COUNT; i++) {
        CAN_0.MB[i].CS.R = MB_CS(MB_CODE_TX_INACTIVE, 0U);
    }

    CAN_0.IFLAG1.R = 0xFFFFFFFFUL;            /* w1c */
    CAN_0.IMASK1.R = TX_MB_MASK;
    CAN_0.ESR1.R = ESR1_ERRINT | ESR1_BOFFINT | ESR1_RWRNINT | ESR1_TWRNINT;

    /* Pads (16.2.11, 16.2.12): PB0 CAN0_TX (SSS 1, output, fastest slew),
     * PB1 CAN0_RX (input buffer; IMCR 32 SSS 2 selects PB1). */
    SIUL2.MSCR[CAN0_TX_PAD].B.SSS = 1U;
    SIUL2.MSCR[CAN0_TX_PAD].B.OBE = 1U;
    SIUL2.MSCR[CAN0_TX_PAD].B.SRC = 3U;
    SIUL2.MSCR[CAN0_RX_PAD].B.IBE = 1U;
    SIUL2.IMCR[CAN0_RX_IMCR].B.SSS = 2U;

    can_transceiver_init();

    INTC_0.PSR[CAN0_ERR_VECTOR].R = (uint16_t)(INTC_PSR_CPU0 | CAN0_IRQ_PRIORITY);
    INTC_0.PSR[CAN0_BOFF_VECTOR].R = (uint16_t)(INTC_PSR_CPU0 | CAN0_IRQ_PRIORITY);
    INTC_0.PSR[CAN0_MB0_3_VECTOR].R = (uint16_t)(INTC_PSR_CPU0 | CAN0_IRQ_PRIORITY);

    /* Leave freeze mode. Self reception off: nothing here receives.
     * The module joins the bus after 11 recessive bits. */
    CAN_0.MCR.R = MCR_SRXDIS | MCR_MAXMB(MB_COUNT - 1U);
    while (CAN_0.MCR.B.FRZACK != 0U) {
        /* Initialisation only, as above */
    }
}

void flexcan0_send(uint8_t mb, uint16_t id, uint8_t dlc, const uint8_t *data)
{
    uint32_t w0;
    uint32_t w1;

    /* Payload as bytes, most significant first in each word: byte i of
     * the frame is bits 31-8*(i%4) .. of word i/4 (45.3.28). Built with
     * shifts, so the result does not depend on how the compiler lays out
     * DATA.B[]. */
    w0 = ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) | (uint32_t)data[3];
    w1 = ((uint32_t)data[4] << 24) | ((uint32_t)data[5] << 16) |
         ((uint32_t)data[6] << 8) | (uint32_t)data[7];

    /* 45.4.1 Transmit process: inactive code, ID, data, then C/S with
     * CODE 0b1100 (send once) and the DLC. */
    CAN_0.MB[mb].CS.R = MB_CS(MB_CODE_TX_INACTIVE, 0U);
    CAN_0.MB[mb].ID.R = MB_ID_STD(id);
    CAN_0.MB[mb].DATA.W[0] = w0;
    CAN_0.MB[mb].DATA.W[1] = w1;
    CAN_0.MB[mb].CS.R = MB_CS(MB_CODE_TX_DATA, dlc);
}

int flexcan0_inactivate(uint8_t mb)
{
    int pending;
    UBaseType_t mask = taskENTER_CRITICAL_FROM_ISR();

    /* 45.4.6.2: writing C/S of a mailbox that is waiting takes it out of
     * arbitration. A frame already on the bus is finished; then its flag
     * is set as for any frame and the interrupt counts it as sent. */
    pending = (MB_CS_CODE(CAN_0.MB[mb].CS.R) == MB_CODE_TX_DATA) ? 1 : 0;
    if (pending != 0) {
        CAN_0.MB[mb].CS.R = MB_CS(MB_CODE_TX_INACTIVE, 0U);
    }
    taskEXIT_CRITICAL_FROM_ISR(mask);

    return pending;
}

/* Vector 522: mailboxes 0..3 sent their frames */
void CAN0_MB0_3_ISR(void)
{
    BaseType_t woken = pdFALSE;
    uint32_t flags = CAN_0.IFLAG1.R & TX_MB_MASK;
    uint8_t mb;

    CAN_0.IFLAG1.R = flags;                   /* w1c, before the callbacks */
    for (mb = 0U; mb < CAN_TX_MAILBOX_COUNT; mb++) {
        if ((flags & (1UL << mb)) != 0UL) {
            can_tx_complete_from_isr(mb, &woken);
        }
    }
    portYIELD_FROM_ISR(woken);
}

static void can_error_status(void)
{
    uint32_t esr1 = CAN_0.ESR1.R;             /* the read clears the error bits */

    heartbeat_diag.can_esr1_last = esr1;
    heartbeat_diag.can_ecr_last = CAN_0.ECR.R;
    if ((esr1 & ESR1_ERRINT) != 0UL) {
        heartbeat_diag.can_error_irqs = heartbeat_diag.can_error_irqs + 1U;
    }
    if ((esr1 & ESR1_BOFFINT) != 0UL) {
        /* CTRL1[BOFFREC] = 0: the module recovers by itself after 128
         * occurrences of 11 recessive bits (45.3.3). */
        heartbeat_diag.can_bus_off = heartbeat_diag.can_bus_off + 1U;
    }
    CAN_0.ESR1.R = esr1 & (ESR1_ERRINT | ESR1_BOFFINT | ESR1_RWRNINT | ESR1_TWRNINT);
}

/* Vector 520: bit, stuff, form, CRC or ACK error.
 *
 * Without an ACK the module sends the frame again and again, and each
 * attempt is an error: thousands of interrupts a second. So the handler
 * counts one error episode and masks itself (CTRL1[ERRMSK] may be written
 * outside freeze mode, 45.3.3); CanTxTask unmasks it after the next frame
 * that was sent. The error counters keep counting in CAN_ECR. */
void CAN0_ERR_ISR(void)
{
    can_error_status();
    CAN_0.CTRL1.R = CAN_0.CTRL1.R & ~CTRL1_ERRMSK;
}

void flexcan0_rearm_errors(void)
{
    UBaseType_t mask = taskENTER_CRITICAL_FROM_ISR();

    if ((CAN_0.CTRL1.R & CTRL1_ERRMSK) == 0UL) {
        CAN_0.ESR1.R = ESR1_ERRINT;           /* w1c a stale flag first */
        CAN_0.CTRL1.R = CAN_0.CTRL1.R | CTRL1_ERRMSK;
    }
    taskEXIT_CRITICAL_FROM_ISR(mask);
}

/* Vector 521: bus off (the warnings are not enabled: MCR[WRNEN] = 0) */
void CAN0_BOFF_ISR(void)
{
    can_error_status();
}
