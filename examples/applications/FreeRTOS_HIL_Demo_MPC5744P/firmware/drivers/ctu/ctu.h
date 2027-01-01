/* ctu.h - CTU_0: FlexPWM_0 submodule 2 triggers ADC_0 conversions */
#ifndef CTU_H
#define CTU_H

#include <stdint.h>

typedef struct {
    volatile uint32_t triggers;     /* master reloads */
    volatile uint32_t results;      /* words out of FIFO 0 */
    volatile uint32_t wrong;        /* of another channel or ADC */
    volatile uint32_t errors;       /* EFR, or of all that came */
    volatile uint16_t last;
} ctu_stat_t;

extern ctu_stat_t ctu_stat;

void ctu_start(uint16_t delay);     /* MOTC_CLK cycles, trigger to ADC */
void ctu_stop(void);
void ctu_mrs_isr(void);             /* vector 700 */
void ctu_fifo_isr(void);            /* vector 709 */

#endif
