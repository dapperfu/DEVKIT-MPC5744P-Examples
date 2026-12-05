/*
 * xcp_port.c - the XCP server (xcp/) on FlexCAN_0 under FreeRTOS: lock,
 * timestamp, memory ranges, CAN transmit and the command task.
 */
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#include "board.h"
#include "can.h"
#include "xcp_port.h"

#define XCP_TASK_STACK_WORDS   512U

/* Memory map of the linker script (57xx_flash.ld / 57xx_ram.ld) */
#define SRAM_BASE              0x40000000UL
#define SRAM_SIZE              (384UL * 1024UL)
#define LOCAL_DMEM_BASE        0x50800000UL
#define LOCAL_DMEM_SIZE        (64UL * 1024UL)
#define FLASH_BASE             0x01000000UL
#define FLASH_SIZE             (2048UL * 1024UL)

static SemaphoreHandle_t lock;

/* Event channels, in the order used by XCP_EVENT(): cycle time and its
 * ASAM unit code (6 = 1 ms) */
static const xcp_event_desc_t events[] = {
    { XCP_EVENT_1MS,  1,  6 },
    { XCP_EVENT_10MS, 10, 6 },
};

void xcp_port_lock(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
}

void xcp_port_unlock(void)
{
    xSemaphoreGive(lock);
}

/* DAQ timestamp in microseconds, from the 1 ms tick */
uint32_t xcp_port_timestamp(void)
{
    return (uint32_t)xTaskGetTickCount() * (uint32_t)(1000000UL / configTICK_RATE_HZ);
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

/* Called by the server with the lock held, so the transmit buffers have one
 * user at a time. There are several of them: the DAQ packets of the 1 ms
 * event are queued without waiting for the previous frame to leave. */
static int xcp_can_tx(void *ctx, uint32_t id, const uint8_t *data, uint8_t dlc)
{
    (void)ctx;
    return can_send_any(CAN_MB_XCP_TX, CAN_MB_XCP_TX_COUNT, id, data, dlc);
}

static void xcp_task(void *arg)
{
    can_frame_t frame;

    (void)arg;
    for (;;) {
        if (can_receive(&frame, portMAX_DELAY) == 0) {
            xcp_can_rx(frame.data, frame.dlc);
        }
    }
}

int xcp_port_start(unsigned priority)
{
    lock = xSemaphoreCreateMutex();
    if (lock == NULL) {
        return -1;
    }

    xcp_can_init(xcp_can_tx, NULL, CAN_ID_XCP_RES);
    xcp_set_events(events, (uint8_t)(sizeof events / sizeof events[0]));

    if (xTaskCreate(xcp_task, "xcp", XCP_TASK_STACK_WORDS, NULL,
                    (UBaseType_t)priority, NULL) != pdPASS) {
        return -1;
    }
    return 0;
}
