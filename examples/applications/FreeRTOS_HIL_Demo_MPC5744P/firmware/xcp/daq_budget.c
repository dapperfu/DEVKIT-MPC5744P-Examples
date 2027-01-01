/* daq_budget.c - bus load of the DAQ lists a master sets up.
 * Implements: HIL-SRS-017 */
#include <string.h>
#include "daq_budget.h"

/* Standard frame with 8 data bytes: 111 bits with the intermission, and at
 * most 24 stuff bits */
#define FRAME_BITS 135U

void daq_budget_init(daq_budget_t *b, const uint16_t *period_ms, uint32_t events)
{
    memset(b, 0, sizeof *b);
    b->period_ms = period_ms;
    b->events = events;
}

static uint32_t list_load(const daq_budget_t *b, uint32_t i)
{
    uint32_t period;

    if (b->list[i].event >= b->events) {
        return 0U;                  /* never raised */
    }
    period = (uint32_t)b->period_ms[b->list[i].event] *
             ((b->list[i].prescaler != 0U) ? b->list[i].prescaler : 1U);
    return ((uint32_t)b->list[i].odts * FRAME_BITS * 1000U) / period;
}

uint32_t daq_budget_load(const daq_budget_t *b, uint32_t with_selected)
{
    uint32_t i;
    uint32_t sum = 0U;

    for (i = 0U; i < DAQ_LISTS; i++) {
        if ((b->list[i].running != 0U) ||
            ((with_selected != 0U) && (b->list[i].selected != 0U))) {
            sum += list_load(b, i);
        }
    }
    return sum;
}

int daq_budget_check(daq_budget_t *b, const uint8_t *c, uint32_t len,
                     uint32_t limit_bps)
{
    uint32_t i;
    uint32_t d = (len >= 4U) ? (((uint32_t)c[2] << 8) | c[3]) : DAQ_LISTS;

    if (len == 0U) {
        return 0;
    }
    switch (c[0]) {
    case 0xFFU:                     /* CONNECT, DISCONNECT, FREE_DAQ */
    case 0xFEU:
    case 0xD6U:
        memset(b->list, 0, sizeof b->list);
        break;
    case 0xD4U:                     /* ALLOC_ODT */
        if ((len >= 5U) && (d < DAQ_LISTS)) {
            b->list[d].odts = c[4];
        }
        break;
    case 0xE0U:                     /* SET_DAQ_LIST_MODE */
        if ((len >= 7U) && (d < DAQ_LISTS)) {
            b->list[d].event = (uint16_t)(((uint32_t)c[4] << 8) | c[5]);
            b->list[d].prescaler = c[6];
        }
        break;
    case 0xDEU:                     /* START_STOP_DAQ_LIST */
        if (d >= DAQ_LISTS) {
            break;
        }
        if (c[1] == 0U) {
            b->list[d].running = 0U;
        } else if (c[1] == 2U) {
            b->list[d].selected = 1U;
        } else if (c[1] == 1U) {
            uint8_t was = b->list[d].running;

            b->list[d].running = 1U;
            if (daq_budget_load(b, 0U) > limit_bps) {
                b->list[d].running = was;
                return 1;
            }
        }
        break;
    case 0xDDU:                     /* START_STOP_SYNCH */
        if (len < 2U) {
            break;
        }
        if ((c[1] == 1U) && (daq_budget_load(b, 1U) > limit_bps)) {
            return 1;
        }
        for (i = 0U; i < DAQ_LISTS; i++) {
            if (c[1] == 0U) {
                b->list[i].running = 0U;
            } else if (b->list[i].selected != 0U) {
                b->list[i].running = (c[1] == 1U) ? 1U : 0U;
                b->list[i].selected = 0U;
            }
        }
        break;
    default:
        break;
    }
    return 0;
}
