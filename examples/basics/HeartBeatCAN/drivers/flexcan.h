/*
 * @file flexcan.h
 * @brief FlexCAN_0 classical CAN transmit, four mailboxes.
 *
 * Spec section 6.3. Verifies: HBC-T005, HBC-T006, HBC-T014.
 */
#ifndef FLEXCAN_H
#define FLEXCAN_H

#include <stdint.h>

/** @brief Mailbox accepted the frame. */
#define FLEXCAN_OK      0
/** @brief Mailbox was still busy. The frame was not queued. */
#define FLEXCAN_BUSY    1
/** @brief Controller is bus-off. The frame was not queued. */
#define FLEXCAN_BUSOFF  2

/**
 * @brief Initialise FlexCAN_0 at 500 kbit/s, standard identifiers.
 * @note Mailboxes 0..3 are transmit. Reception is disabled.
 */
void flexcan_init(void);

/**
 * @brief Submit one data frame if the mailbox and the bus allow it.
 * @param mb   Mailbox 0..3.
 * @param id   11-bit standard identifier.
 * @param data Payload. Bytes past dlc are sent as zero.
 * @param dlc  1 to 8.
 * @return FLEXCAN_OK, FLEXCAN_BUSY, or FLEXCAN_BUSOFF.
 */
int flexcan_submit(uint8_t mb, uint16_t id, const uint8_t *data, uint8_t dlc);

/**
 * @brief Report whether the controller is in the bus-off state.
 * @return 1 when ESR1[FLTCONF] is bus-off, otherwise 0.
 */
int flexcan_is_bus_off(void);

/** @brief Transmit-complete, error, and bus-off handlers. */
void flexcan_mb_isr(void);
void flexcan_err_isr(void);
void flexcan_boff_isr(void);

#endif /* FLEXCAN_H */
