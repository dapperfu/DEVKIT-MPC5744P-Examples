/*
 * main.c - XCP on CAN bootloader for the DEVKIT-MPC5744P
 *
 * It is the first program after every reset. It starts the application at
 * once, without touching clocks or peripherals, unless
 *  - the application asked for it (XCP PROGRAM_START), or
 *  - SW1 is held down during the reset, or
 *  - there is no complete application in flash.
 * Then it waits for an XCP master on CAN that programs a new one. The red LED
 * is on meanwhile, and the blue one flickers while the flash is written.
 *
 * Test HW:   DEVKIT-MPC5744P
 * CAN:       500 kbit/s on the board's CAN connector (FlexCAN_0, PB0/PB1),
 *            commands 0x7E0, answers 0x7E1
 * Fsys:      160 MHz PLL with 40 MHz crystal reference
 */
#include "MPC5744P.h"
#include "project.h"
#include "compiler_api.h"
#include "board.h"
#include "boot_time.h"
#include "boot_xcp.h"
#include "can.h"
#include "image.h"
#include "mode_entry.h"
#include "xcp_pgm.h"

extern const uint8_t boot_vectors[];       /* boot_vectors.S */
extern void jump_to(uint32_t entry);

/* Whether the application asked for the bootloader. Answers once: the next
 * reset starts the application again. */
static int requested(void)
{
    if (MC_RGM.FRET.R != BOOT_REQUEST_FRET) {
        return 0;
    }
    MC_RGM.FRET.R = FRET_RESET_VALUE;
    return 1;
}

/* SW1, with its pad left as it is after a reset */
static int button_held(void)
{
    volatile uint32_t wait;
    uint8_t down;

    SIUL2.MSCR[PIN_SW1].B.IBE = 1;
    for (wait = 0; wait < 100U; wait++) {} /* the input settles */
    down = (uint8_t)(SIUL2.GPDI[PIN_SW1].R & 1U);
    SIUL2.MSCR[PIN_SW1].B.IBE = 0;
    return (int)down;
}

__attribute__ ((section(".text")))
int main(void)
{
    uint32_t entry;
    int handed_over;

    MTSPR(63, (uint32_t)boot_vectors);     /* IVPR */

    handed_over = requested();
    if (!handed_over && !button_held() && image_bootable(&entry)) {
        jump_to(entry);
    }

    MC_ME.RUN_PC[1].R = 0x000000FE;    /* on in every run mode: */
    MC_ME.PCTL30.B.RUN_CFG = 0x1;      /* PIT_0 */
    MC_ME.PCTL79.B.RUN_CFG = 0x1;      /* FlexCAN_0 */
    system160mhz();                    /* sysclk = 160 MHz */

    SIUL2.GPDO[PIN_LED_RED].R = 0;     /* on (active low) */
    SIUL2.GPDO[PIN_LED_BLUE].R = 1;
    SIUL2.MSCR[PIN_LED_RED].B.OBE = 1;
    SIUL2.MSCR[PIN_LED_BLUE].B.OBE = 1;

    boot_time_init();
    can_init(CAN_ID_XCP_CMD);
    boot_xcp_run(handed_over);
    return 0;
}
