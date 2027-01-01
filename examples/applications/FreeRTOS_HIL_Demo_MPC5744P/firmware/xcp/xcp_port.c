/*
 * xcp_port.c - the XCP server on FlexCAN_0 under FreeRTOS: lock,
 * memory ranges, event channels, bandwidth budget and the command task.
 * Implements: HIL-SRS-016, HIL-SRS-017
 */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "board_config.h"
#include "calibration.h"
#include "daq_budget.h"
#include "xcp_port.h"

#define ERR_DAQ_CONFIG 0x2AU
#define COMMANDS       16U

const uint16_t xcp_event_ms[XCP_EVENTS] =
    { 1U, 2U, 5U, 10U, 20U, 50U, 100U, 250U, 500U, 1000U };

/* name, cycle, ASAM unit (6: 1 ms, 8: 100 ms, 9: 1 s) */
static const xcp_event_desc_t events[XCP_EVENTS] = {
    { "DAQ_Fast", 1, 6 },    { "DAQ_2ms", 2, 6 },     { "DAQ_5ms", 5, 6 },
    { "DAQ_10ms", 10, 6 },   { "DAQ_20ms", 20, 6 },   { "DAQ_50ms", 50, 6 },
    { "DAQ_100ms", 100, 6 }, { "DAQ_250ms", 250, 6 }, { "DAQ_500ms", 5, 8 },
    { "DAQ_1s", 1, 9 },
};

volatile uint32_t xcp_refused;

static SemaphoreHandle_t lock;
static QueueHandle_t commands;
static daq_budget_t budget;

void xcp_port_lock(void)
{
    (void)xSemaphoreTake(lock, portMAX_DELAY);
}

void xcp_port_unlock(void)
{
    (void)xSemaphoreGive(lock);
}

static int in_range(unsigned long addr, unsigned long len, unsigned long base,
                    unsigned long size)
{
    return (addr >= base) && (len <= size) && ((addr - base) <= (size - len));
}

int xcp_mem_ok(const void *ptr, unsigned long len, int write)
{
    unsigned long addr = (unsigned long)ptr;

    if (in_range(addr, len, 0x40000000UL, 384UL * 1024UL) ||    /* SRAM */
        in_range(addr, len, 0x50800000UL, 64UL * 1024UL)) {     /* D-MEM */
        return 1;
    }
    return ((write == 0) && in_range(addr, len, 0x01000000UL, 2048UL * 1024UL))
           ? 1 : 0;                                             /* flash */
}

static int xcp_tx(void *ctx, uint32_t id, const uint8_t *data, uint8_t dlc)
{
    (void)ctx;
    return can_send(0U, CAN_TX_XCP, id, data, dlc);
}

int xcp_port_init(void)
{
    static StaticSemaphore_t mutex;
    static StaticQueue_t queue;
    static uint8_t store[COMMANDS * sizeof(can_frame_t)];

    lock = xSemaphoreCreateMutexStatic(&mutex);
    commands = xQueueCreateStatic(COMMANDS, sizeof(can_frame_t), store, &queue);
    daq_budget_init(&budget, xcp_event_ms, XCP_EVENTS);
    xcp_can_init(xcp_tx, NULL, ID_XCP_DTO);
    xcp_set_events(events, (uint8_t)XCP_EVENTS);
    return 0;
}

void xcp_port_rx(const can_frame_t *f)
{
    (void)xQueueSend(commands, f, 0);
}

void xcp_task(void *arg)
{
    can_frame_t f;

    (void)arg;
    for (;;) {
        uint32_t limit;

        if (xQueueReceive(commands, &f, portMAX_DELAY) != pdPASS) {
            continue;
        }
        limit = CAN0_BitRate_kbps * 10U * cal_u(CAN0_DaqBudget_pct, 1U, 90U);
        if (daq_budget_check(&budget, f.data, f.dlc, limit) != 0) {
            static const uint8_t err[2] = { 0xFEU, ERR_DAQ_CONFIG };

            xcp_refused++;
            (void)can_send(0U, CAN_TX_XCP, ID_XCP_DTO, err, 2U);
        } else {
            xcp_can_rx(f.data, f.dlc);
        }
    }
}
