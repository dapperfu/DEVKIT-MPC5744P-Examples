/*
 * flexcan0.h - FlexCAN_0 on the DEVKIT-MPC5744P: 500 kbit/s classical CAN,
 * standard identifiers, transmit only, interrupt driven.
 *
 * The driver owns the registers; CanTxTask (src/can_tx_task.c) owns the
 * transmit mailboxes and is the only caller of flexcan0_send() and
 * flexcan0_inactivate().
 */
#ifndef FLEXCAN0_H
#define FLEXCAN0_H

#include <stdint.h>

#include "FreeRTOS.h"

/* Set up FlexCAN_0, its pads and its interrupts, and leave freeze mode.
 * The peripheral clock (MC_ME PCTL79) must be on. Call before the
 * scheduler starts. Implements: HB-CAN-001, HB-CAN-007, HB-BRD-001 */
void flexcan0_init(void);

/* Load mailbox mb (0..CAN_TX_MAILBOX_COUNT-1) with a data frame and ask
 * for its transmission. The mailbox must be free. */
void flexcan0_send(uint8_t mb, uint16_t id, uint8_t dlc, const uint8_t *data);

/* Take a pending mailbox back (RM 45.4.6.2 Mailbox inactivation). Returns 1
 * when it was still waiting to be sent, 0 when it had already gone. */
int flexcan0_inactivate(uint8_t mb);

/* Enable the error interrupt again after it masked itself (see
 * CAN0_ERR_ISR). CanTxTask calls it after each frame that was sent. */
void flexcan0_rearm_errors(void);

/* Called from the transmit-complete interrupt, once per mailbox that has
 * sent its frame. Defined by CanTxTask. */
void can_tx_complete_from_isr(uint8_t mb, BaseType_t *higher_priority_woken);

/* Interrupt handlers for the INTC vector table (software vector mode,
 * MPC5744PRM 7.4.6.2 Interrupt vector assignments, p. 193) */
void CAN0_ERR_ISR(void);       /* vector 520: CAN_ESR1[ERRINT] */
void CAN0_BOFF_ISR(void);      /* vector 521: CAN_ESR1[BOFFINT], TWRNINT, RWRNINT */
void CAN0_MB0_3_ISR(void);     /* vector 522: message buffers 0..3 */

#endif /* FLEXCAN0_H */
