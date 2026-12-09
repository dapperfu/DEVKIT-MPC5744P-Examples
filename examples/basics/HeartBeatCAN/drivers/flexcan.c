/*
 * @file flexcan.c
 * @brief FlexCAN_0 at 500 kbit/s with four transmit mailboxes.
 *
 * Reference: MPC5744PRM
 * Revision: 6, 06/2016
 * Section: 45.5.1 initialization p. 1399; 45.3.3 CTRL1 p. 1323;
 *          45.3.9 ESR1 p. 1331; 45.3.28 message buffer p. 1357;
 *          45.4.1 transmit p. 1366; 16.2.11 MSCRn p. 497
 * Requirement: spec section 6.3, HBC-T014
 * Rationale: BOFFREC stays clear, so the module leaves bus-off on its
 *            own after 128 sequences of 11 recessive bits (45.3.3).
 *            Software does not submit while FLTCONF reports bus-off,
 *            and it does not burst the frames it skipped.
 * Verification: HBC-T005, HBC-T006, HBC-T014
 *
 * Board: SCH-29333 Rev. E1 sheet 11. FlexCAN_0 reaches the wire through
 * the MC33FS6522 on the 12 V barrel jack, via J174.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "board_config.h"
#include "diagnostics.h"
#include "flexcan.h"
#include "stm.h"

#define FLEXCAN_MCR_MDIS     0x80000000UL
#define FLEXCAN_MCR_FRZ      0x40000000UL
#define FLEXCAN_MCR_HALT     0x10000000UL
#define FLEXCAN_MCR_SRXDIS   0x00020000UL
#define FLEXCAN_MCR_MAXMB(n) ((uint32_t)(n) & 0x7FUL)

/* 40 MHz oscillator, 16 time quanta, 500 kbit/s. Same timing word as the
 * other CAN examples, plus the bus-off and error masks. LBUF stays 0 so
 * the lowest identifier is sent first when mailboxes are both pending. */
#define FLEXCAN_CTRL1_TIMING  0x04DB0086UL
#define FLEXCAN_CTRL1_BOFFMSK 0x00008000UL
#define FLEXCAN_CTRL1_ERRMSK  0x00004000UL

#define FLEXCAN_MB_INACTIVE  0x8UL
#define FLEXCAN_MB_TX_DATA   0xCUL
#define FLEXCAN_MB_COUNT     64U
#define FLEXCAN_SPIN_LIMIT   1000000UL

#define FLEXCAN_PSR_CPU0     0x8000U

static uint32_t flexcan_cs(uint32_t code, uint8_t dlc)
{
    return (code << 24) | (((uint32_t)dlc & 0xFUL) << 16);
}

static uint32_t flexcan_code(uint32_t cs)
{
    return (cs >> 24) & 0xFUL;
}

/**
 * @brief Pack up to 8 payload bytes into the two big-endian buffer words.
 * @param data Payload.
 * @param dlc  Length.
 * @param w0   First word.
 * @param w1   Second word.
 * @note The buffer stores byte 0 in the top of the first word (45.3.28).
 *       Shifts keep that independent of the CPU endianness.
 */
static void flexcan_pack(const uint8_t *data, uint8_t dlc,
                         uint32_t *w0, uint32_t *w1)
{
    uint8_t raw[8];
    uint8_t i;

    for (i = 0U; i < 8U; i++) {
        raw[i] = 0U;
    }
    for (i = 0U; (i < dlc) && (i < 8U); i++) {
        raw[i] = data[i];
    }
    *w0 = ((uint32_t)raw[0] << 24) | ((uint32_t)raw[1] << 16) |
          ((uint32_t)raw[2] << 8) | (uint32_t)raw[3];
    *w1 = ((uint32_t)raw[4] << 24) | ((uint32_t)raw[5] << 16) |
          ((uint32_t)raw[6] << 8) | (uint32_t)raw[7];
}

int flexcan_is_bus_off(void)
{
    int off;

    /* FLTCONF 1x is bus-off (45.3.9). Values 2 and 3. */
    off = (CAN_0.ESR1.B.FLTCONF >= 2U) ? 1 : 0;
    return off;
}

static void flexcan_rearm_errors(void)
{
    if ((CAN_0.CTRL1.R & FLEXCAN_CTRL1_ERRMSK) == 0UL) {
        CAN_0.ESR1.R = 0x00000002UL;
        CAN_0.CTRL1.R = CAN_0.CTRL1.R | FLEXCAN_CTRL1_ERRMSK;
    }
}

void flexcan_init(void)
{
    uint32_t i;
    uint32_t spins;

    /*
     * Reference: MPC5744PRM Rev. 6, 45.5.1, p. 1399.
     * Select the oscillator while disabled, then enable into freeze.
     */
    CAN_0.MCR.R = CAN_0.MCR.R | FLEXCAN_MCR_MDIS;
    CAN_0.CTRL1.R = 0UL;
    CAN_0.MCR.R = FLEXCAN_MCR_FRZ | FLEXCAN_MCR_HALT |
                  FLEXCAN_MCR_MAXMB(FLEXCAN_MB_COUNT - 1U);
    spins = 0U;
    while ((CAN_0.MCR.B.FRZACK == 0U) && (spins < FLEXCAN_SPIN_LIMIT)) {
        spins++;
    }

    CAN_0.CTRL1.R = FLEXCAN_CTRL1_TIMING | FLEXCAN_CTRL1_BOFFMSK |
                    FLEXCAN_CTRL1_ERRMSK;
    CAN_0.CTRL2.R = 0UL;

    for (i = 0U; i < FLEXCAN_MB_COUNT; i++) {
        CAN_0.MB[i].CS.R = 0UL;
        CAN_0.MB[i].ID.R = 0UL;
        CAN_0.MB[i].DATA.W[0] = 0UL;
        CAN_0.MB[i].DATA.W[1] = 0UL;
    }
    for (i = 0U; i < HBC_SLOT_COUNT; i++) {
        CAN_0.MB[i].CS.R = flexcan_cs(FLEXCAN_MB_INACTIVE, 0U);
    }

    CAN_0.IFLAG1.R = 0xFFFFFFFFUL;
    CAN_0.IMASK1.R = (1UL << HBC_SLOT_COUNT) - 1UL;
    CAN_0.ESR1.R = 0x00030006UL;

    /*
     * Reference: MPC5744PRM Rev. 6, 16.2.11 and 16.2.12.
     * PB0 is CAN0_TX (SSS 1). PB1 is CAN0_RX through IMCR 32 SSS 2.
     */
    SIUL2.MSCR[BOARD_PAD_CAN_TX].B.SSS = BOARD_CAN_TX_SSS;
    SIUL2.MSCR[BOARD_PAD_CAN_TX].B.OBE = 1U;
    SIUL2.MSCR[BOARD_PAD_CAN_TX].B.SRC = 3U;
    SIUL2.MSCR[BOARD_PAD_CAN_RX].B.IBE = 1U;
    SIUL2.IMCR[BOARD_CAN_RX_IMCR].B.SSS = BOARD_CAN_RX_SSS;

    INTC_0.PSR[BOARD_CAN_ERR_VECTOR].R =
        (uint16_t)(FLEXCAN_PSR_CPU0 | BOARD_IRQ_CAN);
    INTC_0.PSR[BOARD_CAN_BOFF_VECTOR].R =
        (uint16_t)(FLEXCAN_PSR_CPU0 | BOARD_IRQ_CAN);
    INTC_0.PSR[BOARD_CAN_MB_VECTOR].R =
        (uint16_t)(FLEXCAN_PSR_CPU0 | BOARD_IRQ_CAN);

    CAN_0.MCR.R = FLEXCAN_MCR_SRXDIS | FLEXCAN_MCR_MAXMB(FLEXCAN_MB_COUNT - 1U);
    spins = 0U;
    while ((CAN_0.MCR.B.FRZACK != 0U) && (spins < FLEXCAN_SPIN_LIMIT)) {
        spins++;
    }
}

int flexcan_submit(uint8_t mb, uint16_t id, const uint8_t *data, uint8_t dlc)
{
    uint32_t w0;
    uint32_t w1;
    uint32_t code;
    int status;

    status = FLEXCAN_OK;
    if (mb >= HBC_SLOT_COUNT) {
        status = FLEXCAN_BUSY;
    } else if (flexcan_is_bus_off() != 0) {
        status = FLEXCAN_BUSOFF;
        diag_bus_off_skip();
    } else {
        code = flexcan_code(CAN_0.MB[mb].CS.R);
        if (code == FLEXCAN_MB_TX_DATA) {
            status = FLEXCAN_BUSY;
            diag_tx_busy(mb);
        } else {
            flexcan_pack(data, dlc, &w0, &w1);
            CAN_0.MB[mb].CS.R = flexcan_cs(FLEXCAN_MB_INACTIVE, 0U);
            CAN_0.MB[mb].ID.R = ((uint32_t)id & 0x7FFUL) << 18;
            CAN_0.MB[mb].DATA.W[0] = w0;
            CAN_0.MB[mb].DATA.W[1] = w1;
            CAN_0.MB[mb].CS.R = flexcan_cs(FLEXCAN_MB_TX_DATA, dlc);
            diag_tx_submit(mb, stm_now());
            flexcan_rearm_errors();
        }
    }
    return status;
}

void flexcan_mb_isr(void)
{
    BaseType_t woken;
    uint32_t flags;
    uint8_t mb;
    uint32_t now;

    woken = pdFALSE;
    now = stm_now();
    flags = CAN_0.IFLAG1.R & ((1UL << HBC_SLOT_COUNT) - 1UL);
    CAN_0.IFLAG1.R = flags;
    for (mb = 0U; mb < HBC_SLOT_COUNT; mb++) {
        if ((flags & (1UL << mb)) != 0UL) {
            diag_tx_complete(mb, now);
        }
    }
    portYIELD_FROM_ISR(woken);
}

void flexcan_err_isr(void)
{
    uint32_t esr;

    esr = CAN_0.ESR1.R;
    diag_can_error(esr, CAN_0.ECR.R);
    CAN_0.ESR1.R = esr & 0x00030006UL;
    /* An unacknowledged frame retries and would storm this interrupt. */
    CAN_0.CTRL1.R = CAN_0.CTRL1.R & ~FLEXCAN_CTRL1_ERRMSK;
}

void flexcan_boff_isr(void)
{
    uint32_t esr;

    esr = CAN_0.ESR1.R;
    diag_can_error(esr, CAN_0.ECR.R);
    diag_bus_off_event();
    CAN_0.ESR1.R = esr & 0x00030006UL;
}
