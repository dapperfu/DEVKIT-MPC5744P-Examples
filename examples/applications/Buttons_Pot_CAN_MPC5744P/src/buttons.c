/*
 * buttons.c - the two user buttons of the DEVKIT-MPC5744P, SW1 (PF12) and
 * SW2 (PF13), debounced.
 */
#include "MPC5744P.h"
#include "project.h"
#include "board.h"
#include "buttons.h"

static const uint8_t pin[BUTTON_COUNT] = { PIN_SW1, PIN_SW2 };

static uint8_t last[BUTTON_COUNT];     /* previous sample */
static uint8_t down[BUTTON_COUNT];     /* debounced state */
static uint8_t pressed[BUTTON_COUNT];  /* went down in the latest sample */

void buttons_init(void)
{
    uint8_t i;

    for (i = 0; i < BUTTON_COUNT; i++) {
        SIUL2.MSCR[pin[i]].B.SSS = 0;  /* GPIO */
        SIUL2.MSCR[pin[i]].B.OBE = 0;
        SIUL2.MSCR[pin[i]].B.IBE = 1;  /* input */
    }
}

void buttons_sample(void)
{
    uint8_t i;
    uint8_t now;

    for (i = 0; i < BUTTON_COUNT; i++) {
        now = (uint8_t)(SIUL2.GPDI[pin[i]].R & 1U);
        pressed[i] = 0;
        if ((now == last[i]) && (now != down[i])) {
            down[i] = now;
            pressed[i] = now;
        }
        last[i] = now;
    }
}

uint8_t button_is_down(uint8_t button)
{
    return down[button];
}

uint8_t button_was_pressed(uint8_t button)
{
    return pressed[button];
}
