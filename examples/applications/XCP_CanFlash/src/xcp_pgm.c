/*
 * xcp_pgm.c - what the application and the bootloader have in common for XCP
 * flash programming.
 */
#include "MPC5744P.h"
#include "compiler_api.h"
#include "flash_map.h"
#include "xcp_pgm.h"

uint8_t xcp_pgm_processor_info(uint8_t *res)
{
    res[0] = XCP_PID_RES;
    res[1] = XCP_PGM_PROPERTIES;
    res[2] = (uint8_t)FLASH_SECTORS;
    return 3;
}

/* cmd: code, mode (0 start address, 1 length, 2 length of the name), sector */
uint8_t xcp_pgm_sector_info(const uint8_t *cmd, uint8_t len, uint8_t *res)
{
    uint32_t value;

    res[0] = XCP_PID_ERR;
    if (len < 3U) {
        res[1] = XCP_ERR_SYNTAX;
        return 2;
    }
    if (cmd[2] >= FLASH_SECTORS) {
        res[1] = XCP_ERR_OUT_OF_RANGE;
        return 2;
    }
    if (cmd[1] > 2U) {
        res[1] = XCP_ERR_MODE_NOT_VALID;
        return 2;
    }

    res[0] = XCP_PID_RES;
    if (cmd[1] == 2U) {
        res[1] = 0;                    /* the sectors have no names */
        return 2;
    }
    value = (cmd[1] == 0U) ? flash_sectors[cmd[2]].start
                           : flash_sectors[cmd[2]].size;
    res[1] = cmd[2];                   /* clear sequence number */
    res[2] = cmd[2];                   /* program sequence number */
    res[3] = 0;                        /* programming method: sequential */
    res[4] = (uint8_t)(value >> 24);   /* Motorola byte order */
    res[5] = (uint8_t)(value >> 16);
    res[6] = (uint8_t)(value >> 8);
    res[7] = (uint8_t)value;
    return 8;
}

void chip_reset(void)
{
    uint32_t wait;

    /* Leave the PLLs in an orderly way: DRUN on the internal oscillator, with
     * the PLLs off. The reset comes also if this does not succeed. */
    MC_ME.DRUN_MC.R = 0x00130030;
    MC_ME.MCTL.R = 0x30005AF0;
    MC_ME.MCTL.R = 0x3000A50F;
    for (wait = 0; (wait < 100000U) && (MC_ME.GS.B.S_MTRANS != 0U); wait++) {}

    PPCASM(" wrteei 0 ");
    MC_ME.MCTL.R = 0x00005AF0;         /* mode RESET (functional), key */
    MC_ME.MCTL.R = 0x0000A50F;         /* and inverted key */
    for (;;) {}
}
