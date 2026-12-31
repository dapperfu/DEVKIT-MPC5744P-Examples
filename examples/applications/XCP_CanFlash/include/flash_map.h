/*
 * flash_map.h - the code flash of the MPC5744P as the bootloader and the
 * application share it (Reference Manual Rev. 6, table 5-4).
 *
 *   0x00F98000  32 KB   bootloader (boot location 0, read-while-write
 *                       partition 1)
 *   0x00FA0000  384 KB  application, six 64 KB sectors. The first starts with
 *                       the application's boot header (boot location 2)
 *   0x01000000  2 MB    application, eight 256 KB sectors
 *
 * This is where the repository's linker script puts every example, so the
 * bootloader programs any of them as it is.
 */
#ifndef FLASH_MAP_H_
#define FLASH_MAP_H_

#include <stdint.h>

#define BOOT_FLASH_BASE      0x00F98000UL
#define BOOT_FLASH_SIZE      0x00008000UL
#define APP_FLASH_BASE       0x00FA0000UL
#define APP_FLASH_END        0x01200000UL   /* first address after it */

/* Boot header: the RCHW with the boot ID 0x5A and the VLE flag, then the
 * address of the first instruction */
#define BOOT_HEADER_MASK     0x01FF0000UL
#define BOOT_HEADER_VALUE    0x015A0000UL

#define FLASH_SECTORS        14U

typedef struct {
    uint32_t start;
    uint32_t size;
    uint8_t  reg;     /* LOCK and SEL register: 1 (64 KB) or 2 (256 KB) */
    uint8_t  bit;     /* the sector's bit in them */
} flash_sector_t;

/* The application's sectors, by address */
extern const flash_sector_t flash_sectors[FLASH_SECTORS];

/* The sector number addr is in, or -1 when it is not application flash */
int flash_sector_of(uint32_t addr);

#endif /* FLASH_MAP_H_ */
