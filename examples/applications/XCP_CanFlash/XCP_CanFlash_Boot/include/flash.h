/*
 * flash.h - erase, program and read the application's flash (C55FMC).
 *
 * The bootloader executes from read-while-write partition 1. The
 * application's sectors are in partitions 4 to 7, so code runs from flash
 * while one of them is erased or programmed.
 */
#ifndef FLASH_H_
#define FLASH_H_

#include <stdint.h>
#include "flash_map.h"

#define FLASH_PAGE_SIZE   128U         /* the most one program operation takes */
#define FLASH_PAGE_WORDS  (FLASH_PAGE_SIZE / 4U)
#define FLASH_BLANK       0xFFFFFFFFUL

/* All return 0, or -1 when the flash reports a failure. */
int flash_erase(const flash_sector_t *sector);

/* Program the doublewords of the page whose bit in mask is set (bit 0: the
 * first), and read them back. The flash takes each of them once per erase. */
int flash_program(uint32_t page, const uint32_t data[FLASH_PAGE_WORDS],
                  uint32_t mask);

/* Read a word. -1: it has an ECC error, as after an interrupted erase. */
int flash_load32(uint32_t addr, uint32_t *value);

/* Called over and over while the flash is busy. Provided by boot_xcp.c. */
void flash_busy(void);

#endif /* FLASH_H_ */
