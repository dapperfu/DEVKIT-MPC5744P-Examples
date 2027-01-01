/* daq_budget.h - bus load of the DAQ lists a master sets up; no hardware */
#ifndef DAQ_BUDGET_H
#define DAQ_BUDGET_H

#include <stdint.h>

#define DAQ_LISTS 10U

typedef struct {
    const uint16_t *period_ms;      /* of each event channel */
    uint32_t events;
    struct {
        uint8_t odts;
        uint8_t selected;
        uint8_t running;
        uint8_t prescaler;
        uint16_t event;
    } list[DAQ_LISTS];
} daq_budget_t;

void daq_budget_init(daq_budget_t *b, const uint16_t *period_ms, uint32_t events);
/* Look at a command before the server does. Nonzero: starting these lists
 * takes more than limit_bps. The server must not get that command. */
int daq_budget_check(daq_budget_t *b, const uint8_t *cmd, uint32_t len,
                     uint32_t limit_bps);
uint32_t daq_budget_load(const daq_budget_t *b, uint32_t with_selected); /* bit/s */

#endif
