/*
 * gpio.c - ten SIUL2 GPIO outputs and the ISR probe on PF8.
 *
 * Implements: SQ-GPIO-001, SQ-GPIO-002
 */
#include "MPC5744P.h"

#include "sq_config.h"
#include "sq_gpio.h"

static const uint8_t gpio_pads[SQ_GPIO_COUNT] = {
    SQ_GPIO10_PAD,  /* bit 0 */
    SQ_GPIO09_PAD,
    SQ_GPIO08_PAD,
    SQ_GPIO07_PAD,
    SQ_GPIO06_PAD,
    SQ_GPIO05_PAD,
    SQ_GPIO04_PAD,
    SQ_GPIO03_PAD,
    SQ_GPIO02_PAD,
    SQ_GPIO01_PAD   /* bit 9 */
};

void sq_gpio_init(void)
{
    uint32_t i;

    for (i = 0U; i < SQ_GPIO_COUNT; i++) {
        SIUL2.GPDO[gpio_pads[i]].R = 0U;
        SIUL2.MSCR[gpio_pads[i]].B.SSS = 0U;
        SIUL2.MSCR[gpio_pads[i]].B.OBE = 1U;
        SIUL2.MSCR[gpio_pads[i]].B.SRC = 3U;
    }

    SIUL2.GPDO[SQ_ISR_PROBE_PAD].R = 0U;
    SIUL2.MSCR[SQ_ISR_PROBE_PAD].B.SSS = 0U;
    SIUL2.MSCR[SQ_ISR_PROBE_PAD].B.OBE = 1U;
    SIUL2.MSCR[SQ_ISR_PROBE_PAD].B.SRC = 3U;
}

void sq_gpio_write_counter(uint32_t counter)
{
    uint32_t bit;

    for (bit = 0U; bit < SQ_GPIO_COUNT; bit++) {
        SIUL2.GPDO[gpio_pads[bit]].R = (counter >> bit) & 1U;
    }
}

void sq_gpio_write_changed(uint32_t counter, uint32_t changed)
{
    uint32_t bit;

    for (bit = 0U; bit < SQ_GPIO_COUNT; bit++) {
        if ((changed & (1U << bit)) != 0U) {
            SIUL2.GPDO[gpio_pads[bit]].R = (counter >> bit) & 1U;
        }
    }
}

uint32_t sq_gpio_write_parallel(uint32_t counter)
{
    /*
     * Mode E: group stores where pads share a port.
     * PF3=bit3, PF4=bit6, PF5=bit7, PF6=bit8, PF7=bit9 — five GPDO writes
     * on port F still, plus PA0/PA1/PA8, PB6, PE13. PGPDO is used when a
     * contiguous mask is available; here pads are sparse so each changed
     * group is still one GPDO per pad, counted as bus writes.
     *
     * Report: always 10 stores for a full parallel update (one per pin),
     * which is the baseline for comparison with changed-bit mode.
     */
    uint32_t stores = 0U;
    uint32_t bit;

    for (bit = 0U; bit < SQ_GPIO_COUNT; bit++) {
        SIUL2.GPDO[gpio_pads[bit]].R = (counter >> bit) & 1U;
        stores++;
    }
    return stores;
}

void sq_isr_probe_high(void)
{
    SIUL2.GPDO[SQ_ISR_PROBE_PAD].R = 1U;
}

void sq_isr_probe_low(void)
{
    SIUL2.GPDO[SQ_ISR_PROBE_PAD].R = 0U;
}
