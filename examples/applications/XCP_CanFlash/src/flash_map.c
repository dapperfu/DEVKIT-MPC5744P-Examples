/*
 * flash_map.c - the sectors of the application's flash, for the bootloader
 * and for the application's answers to an XCP master.
 */
#include "flash_map.h"

#define KB  1024UL

const flash_sector_t flash_sectors[FLASH_SECTORS] = {
    { 0x00FA0000UL,  64U * KB, 1, 0 },
    { 0x00FB0000UL,  64U * KB, 1, 1 },
    { 0x00FC0000UL,  64U * KB, 1, 2 },
    { 0x00FD0000UL,  64U * KB, 1, 3 },
    { 0x00FE0000UL,  64U * KB, 1, 4 },
    { 0x00FF0000UL,  64U * KB, 1, 5 },
    { 0x01000000UL, 256U * KB, 2, 0 },
    { 0x01040000UL, 256U * KB, 2, 1 },
    { 0x01080000UL, 256U * KB, 2, 2 },
    { 0x010C0000UL, 256U * KB, 2, 3 },
    { 0x01100000UL, 256U * KB, 2, 4 },
    { 0x01140000UL, 256U * KB, 2, 5 },
    { 0x01180000UL, 256U * KB, 2, 6 },
    { 0x011C0000UL, 256U * KB, 2, 7 },
};

int flash_sector_of(uint32_t addr)
{
    uint8_t i;

    for (i = 0; i < FLASH_SECTORS; i++) {
        if ((addr >= flash_sectors[i].start) &&
            ((addr - flash_sectors[i].start) < flash_sectors[i].size)) {
            return (int)i;
        }
    }
    return -1;
}
