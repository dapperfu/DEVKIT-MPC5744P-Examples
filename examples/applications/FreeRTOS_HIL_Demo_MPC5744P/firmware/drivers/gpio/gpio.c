/* gpio.c - SIUL2 pads, the three GPIO loopbacks and their interrupts.
 * Implements: HIL-SRS-010, HIL-SRS-011 */
#include "MPC5744P.h"
#include "board_config.h"
#include "gpio.h"
#include "pit.h"

static const uint8_t out_pad[GPIO_LOOPS] =
    { PAD_GPIO_OUT0, PAD_GPIO_OUT1, PAD_GPIO_OUT2 };
static const uint8_t in_pad[GPIO_LOOPS] =
    { PAD_GPIO_IN0, PAD_GPIO_IN1, PAD_GPIO_IN2 };
static const uint8_t in_imcr[GPIO_LOOPS] =
    { IMCR_GPIO_IN0, IMCR_GPIO_IN1, IMCR_GPIO_IN2 };
static const uint8_t in_req[GPIO_LOOPS] =
    { REQ_GPIO_IN0, REQ_GPIO_IN1, REQ_GPIO_IN2 };

gpio_edge_t gpio_edge[GPIO_LOOPS];
static volatile uint32_t written_at[GPIO_LOOPS];

#define MSCR_OUT    0x32000000UL    /* SRC 3, OBE: full drive */
#define MSCR_IBE    0x00080000UL
#define MSCR_HYS    0x00040000UL
#define MSCR_PUS    0x00020000UL    /* pull up, not down */
#define MSCR_PUE    0x00010000UL
#define MSCR_APC    0x00400000UL

void pad_write(uint32_t pad, uint32_t level)
{
    SIUL2.GPDO[pad].R = (level != 0U) ? 1U : 0U;
}

uint32_t pad_read(uint32_t pad)
{
    return SIUL2.GPDI[pad].R & 1U;
}

void pad_output(uint32_t pad, uint32_t level)
{
    pad_write(pad, level);          /* before OBE: starts at its level */
    SIUL2.MSCR[pad].R = MSCR_OUT;
}

void pad_periph_out(uint32_t pad, uint32_t sss)
{
    SIUL2.MSCR[pad].R = MSCR_OUT | sss;
}

void pad_input(uint32_t pad, uint32_t pull)
{
    uint32_t r = MSCR_IBE | MSCR_HYS;

    if (pull != 0U) {
        r |= MSCR_PUE | ((pull == 2U) ? MSCR_PUS : 0U);
    }
    SIUL2.MSCR[pad].R = r;
}

void pad_route(uint32_t imcr, uint32_t sss)
{
    SIUL2.IMCR[imcr].R = sss;
}

void pad_analog(uint32_t pad)
{
    SIUL2.MSCR[pad].R = MSCR_APC;
}

void pad_analog_input(uint32_t pad)
{
    SIUL2.MSCR[pad].R = MSCR_APC | MSCR_IBE | MSCR_HYS;
}

void gpio_init(void)
{
    uint32_t i;
    uint32_t mask = 0U;

    for (i = 0U; i < GPIO_LOOPS; i++) {
        pad_output(out_pad[i], 0U);
        pad_input(in_pad[i], 1U);
        pad_route(in_imcr[i], 1U);
        mask |= 1UL << in_req[i];
    }
    SIUL2.DIRSR0.R = 0U;            /* interrupts, not DMA */
    SIUL2.IREER0.R = mask;
    SIUL2.IFEER0.R = mask;
    SIUL2.DISR0.R = mask;           /* w1c */
    SIUL2.DIRER0.R = mask;
    irq_enable(244U, 4U);
    irq_enable(245U, 4U);
    irq_enable(246U, 4U);
}

void gpio_loop_write(uint32_t loop, uint32_t level)
{
    written_at[loop] = stm_now();
    pad_write(out_pad[loop], level);
}

uint32_t gpio_loop_read(uint32_t loop)
{
    return pad_read(in_pad[loop]);
}

void gpio_isr(void)
{
    uint32_t now = stm_now();
    uint32_t flags = SIUL2.DISR0.R & SIUL2.DIRER0.R;
    uint32_t i;

    SIUL2.DISR0.R = flags;
    for (i = 0U; i < GPIO_LOOPS; i++) {
        if ((flags & (1UL << in_req[i])) != 0U) {
            gpio_edge[i].interval = now - gpio_edge[i].stamp;
            gpio_edge[i].stamp = now;
            gpio_edge[i].latency = now - written_at[i];
            gpio_edge[i].edges++;
        }
    }
}
