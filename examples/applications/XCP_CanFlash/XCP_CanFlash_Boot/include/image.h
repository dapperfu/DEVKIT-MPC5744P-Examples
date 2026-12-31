/*
 * image.h - the application image while an XCP master replaces it.
 *
 * The sector at 0x00FA0000 starts with the boot header, which makes the
 * application bootable. The first image_clear() erases that sector, and what
 * is to be in it stays in RAM until image_commit(), which programs the header
 * last. Power loss or a broken connection at any time before that leaves a
 * board without a bootable application, which starts the bootloader, and
 * never one that starts half an application.
 */
#ifndef IMAGE_H_
#define IMAGE_H_

#include <stdint.h>

typedef enum {
    IMAGE_OK = 0,
    IMAGE_RANGE,       /* not application flash */
    IMAGE_ALIGN,       /* does not start at a sector */
    IMAGE_SEQUENCE,    /* nothing was cleared before */
    IMAGE_FLASH,       /* the flash reports a failure, or was not blank */
    IMAGE_HEADER       /* no valid boot header */
} image_status_t;

/* 1 when the flash holds an application that can be started. entry gets the
 * address of its first instruction. */
int image_bootable(uint32_t *entry);

/* Erase every sector that has a byte in [addr, addr + len). addr must be the
 * start of a sector, so that a second range in a sector that is programmed
 * already gives an error and does not erase the first. */
image_status_t image_clear(uint32_t addr, uint32_t len);

/* Program. The bytes are collected and written by pages of 128. */
image_status_t image_write(uint32_t addr, const uint8_t *data, uint32_t len);

/* Read what will be in flash, programmed yet or not. */
int image_read(uint32_t addr, uint8_t *data, uint32_t len);

/* Write collected bytes to flash, except those of the first sector. */
image_status_t image_flush(void);

/* image_flush, then check that the new image has a boot header and that there
 * is code where it points. */
image_status_t image_check(void);

/* image_check, then program the first sector, header last. */
image_status_t image_commit(void);

/* Forget the changes. The flash has no bootable application afterwards. */
void image_abandon(void);

/* 1 from the first image_clear() to image_commit() or image_abandon() */
int image_changing(void);

#endif /* IMAGE_H_ */
