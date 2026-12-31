/*
 * xcp_port.c - the XCP server (xcp/) on FlexCAN_0, polled from the main
 * loop: timestamp, memory ranges, CAN transmit and receive, and the way into
 * the bootloader for flash programming.
 */
#include <string.h>
#include "MPC5744P.h"
#include "board.h"
#include "can.h"
#include "flash_map.h"
#include "led.h"
#include "xcp_pgm.h"
#include "xcp_port.h"

/* A response or DAQ packet waits this many 10 ms ticks for the one before
 * it to leave the message buffer. Only reached when no node acknowledges. */
#define XCP_TX_WAIT_TICKS      2U

/* Memory map of the linker script (57xx_flash.ld / 57xx_ram.ld) */
#define SRAM_BASE              0x40000000UL
#define SRAM_SIZE              (384UL * 1024UL)
#define LOCAL_DMEM_BASE        0x50800000UL
#define LOCAL_DMEM_SIZE        (64UL * 1024UL)
#define FLASH_BASE             0x01000000UL
#define FLASH_SIZE             (2048UL * 1024UL)

/* The event channel of XCP_EVENT(): cycle time and its ASAM unit code
 * (6 = 1 ms) */
static const xcp_event_desc_t events[] = {
    { XCP_EVENT_10MS, 10, 6 },
};

static uint8_t tx_failed;              /* a packet could not be sent */
static uint8_t bootloader;             /* it is in flash */
static uint8_t connecting;             /* the next answer is CONNECT's */

/* DAQ timestamp in microseconds, from the 10 ms tick */
uint32_t xcp_port_timestamp(void)
{
    return led_ticks() * 10000UL;
}

static int in_range(unsigned long addr, unsigned long len, unsigned long base, unsigned long size)
{
    return (addr >= base) && (len <= size) && ((addr - base) <= (size - len));
}

int xcp_mem_ok(const void *ptr, unsigned long len, int write)
{
    unsigned long addr = (unsigned long)ptr;

    if (in_range(addr, len, SRAM_BASE, SRAM_SIZE) ||
        in_range(addr, len, LOCAL_DMEM_BASE, LOCAL_DMEM_SIZE)) {
        return 1;
    }
    if (!write && in_range(addr, len, FLASH_BASE, FLASH_SIZE)) {
        return 1;
    }
    return 0;
}

/* Responses and DAQ packets share one message buffer and must all arrive,
 * so each waits for the one before it. */
static int xcp_can_tx(void *ctx, uint32_t id, const uint8_t *data, uint8_t dlc)
{
    uint8_t connect[8];
    int ret;

    (void)ctx;
    /* The server knows no flash programming. Add it to what CONNECT offers. */
    if (connecting && bootloader && (dlc == 8U) && (data[0] == XCP_PID_RES)) {
        memcpy(connect, data, sizeof connect);
        connect[1] |= XCP_RESOURCE_PGM;
        data = connect;
    }
    connecting = 0;
    ret = can_send(CAN_MB_XCP_TX, id, data, dlc, XCP_TX_WAIT_TICKS);
    if (ret != 0) {
        tx_failed = 1;
    }
    return ret;
}

/* Flash programming is the bootloader's work: PROGRAM_START restarts the chip
 * into it, and it sends the answer. What a master asks before that is answered
 * here. Returns 1 when the command is done. */
static int program_command(const can_frame_t *frame)
{
    static const uint8_t pending[2] = { XCP_PID_EV, XCP_EV_CMD_PENDING };
    uint8_t res[8];
    uint8_t len;

    if (!bootloader || !xcp_is_connected() || (frame->dlc == 0U)) {
        return 0;
    }

    switch (frame->data[0]) {
    case CC_PROGRAM_START:
        xcp_disconnect();              /* ends the DAQ lists */
        (void)xcp_can_tx(NULL, CAN_ID_XCP_RES, pending, sizeof pending);
        can_flush(CAN_MB_XCP_TX, XCP_TX_WAIT_TICKS);
        MC_RGM.FRET.R = BOOT_REQUEST_FRET;
        chip_reset();
        return 1;

    case CC_GET_PGM_PROCESSOR_INFO:
        len = xcp_pgm_processor_info(res);
        break;

    case CC_GET_SECTOR_INFO:
        len = xcp_pgm_sector_info(frame->data, frame->dlc, res);
        break;

    case CC_PROGRAM_CLEAR:
    case CC_PROGRAM:
    case CC_PROGRAM_NEXT:
    case CC_PROGRAM_MAX:
    case CC_PROGRAM_VERIFY:
    case CC_PROGRAM_RESET:
        res[0] = XCP_PID_ERR;          /* PROGRAM_START comes first */
        res[1] = XCP_ERR_SEQUENCE;
        len = 2;
        break;

    default:
        return 0;
    }
    (void)xcp_can_tx(NULL, CAN_ID_XCP_RES, res, len);
    return 1;
}

void xcp_port_init(void)
{
    bootloader = (uint8_t)((*(const volatile uint32_t *)BOOT_FLASH_BASE &
                            BOOT_HEADER_MASK) == BOOT_HEADER_VALUE);
    xcp_can_init(xcp_can_tx, NULL, CAN_ID_XCP_RES);
    xcp_set_events(events, (uint8_t)(sizeof events / sizeof events[0]));
}

void xcp_port_poll(void)
{
    can_frame_t frame;

    /* The master is gone (nothing acknowledges): end the session, so that
     * DAQ packets no longer hold up the main loop. */
    if (tx_failed) {
        tx_failed = 0;
        xcp_disconnect();
    }

    if ((can_receive(&frame) == 0) && !program_command(&frame)) {
        connecting = (uint8_t)(frame.data[0] == 0xFFU); /* CONNECT */
        xcp_can_rx(frame.data, frame.dlc);
    }
}
