/* tasks_cfg.h - the periodic wait that counts missed deadlines */
#ifndef TASKS_CFG_H
#define TASKS_CFG_H

#include <stdint.h>
#include "FreeRTOS.h"

/* To the next multiple of period_ms; late: counts in RTOS_OverrunCount */
void task_wait(TickType_t *wake, uint32_t period_ms);

#endif
