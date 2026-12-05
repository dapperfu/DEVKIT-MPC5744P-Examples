/*
 * xcp_port.c - the XCP server (xcp/) on FlexCAN_0, polled from the main
 * loop: timestamp, memory ranges, CAN transmit and receive.
 */
#include "board.h"
#include "can.h"
#include "led.h"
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
    int ret;

    (void)ctx;
    ret = can_send(CAN_MB_XCP_TX, id, data, dlc, XCP_TX_WAIT_TICKS);
    if (ret != 0) {
        tx_failed = 1;
    }
    return ret;
}

void xcp_port_init(void)
{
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

    if (can_receive(&frame) == 0) {
        xcp_can_rx(frame.data, frame.dlc);
    }
}
