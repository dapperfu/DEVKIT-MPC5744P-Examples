/*
 * image.c - the application image while an XCP master replaces it, see
 * image.h.
 */
#include "flash.h"
#include "image.h"

#define HEAD_BASE    APP_FLASH_BASE    /* the sector with the boot header */
#define HEAD_SIZE    0x10000UL
#define HEAD_WORDS   (HEAD_SIZE / 4U)
#define IN_HEAD(a)   (((a) - HEAD_BASE) < HEAD_SIZE)

/* That sector, until image_commit(). startup.S need not clear it, which would
 * delay the start of the application. */
static uint32_t head[HEAD_WORDS] __attribute__ ((section(".noinit")));
static uint8_t changing;
static uint8_t failed;                 /* since the last image_clear() */

/* One page being collected. page_base 0: none. */
static uint32_t page_base;
static uint32_t page_new[FLASH_PAGE_WORDS];
static uint32_t page_old[FLASH_PAGE_WORDS];    /* what the flash has */

static int in_app(uint32_t addr, uint32_t len)
{
    return (addr >= APP_FLASH_BASE) && (addr < APP_FLASH_END) &&
           (len <= (APP_FLASH_END - addr));
}

static void head_blank(void)
{
    uint32_t i;

    for (i = 0; i < HEAD_WORDS; i++) {
        head[i] = FLASH_BLANK;
    }
}

static image_status_t page_open(uint32_t base)
{
    uint32_t i;

    for (i = 0; i < FLASH_PAGE_WORDS; i++) {
        if (flash_load32(base + (4U * i), &page_old[i]) != 0) {
            return IMAGE_FLASH;
        }
        page_new[i] = page_old[i];
    }
    page_base = base;
    return IMAGE_OK;
}

image_status_t image_flush(void)
{
    uint32_t mask = 0;
    uint32_t base = page_base;
    uint32_t i;

    if (base == 0U) {
        return IMAGE_OK;
    }
    page_base = 0;
    for (i = 0; i < FLASH_PAGE_WORDS; i += 2U) {
        if ((page_new[i] == page_old[i]) &&
            (page_new[i + 1U] == page_old[i + 1U])) {
            continue;
        }
        if ((page_old[i] != FLASH_BLANK) ||
            (page_old[i + 1U] != FLASH_BLANK)) {
            failed = 1;                /* a doubleword is programmed once */
            return IMAGE_FLASH;
        }
        mask |= 1UL << (i / 2U);
    }
    if (flash_program(base, page_new, mask) != 0) {
        failed = 1;
        return IMAGE_FLASH;
    }
    return IMAGE_OK;
}

/* A word as it will be in flash */
static int word_at(uint32_t addr, uint32_t *value)
{
    if (changing && IN_HEAD(addr)) {
        *value = head[(addr - HEAD_BASE) / 4U];
        return 0;
    }
    if ((page_base != 0U) && ((addr - page_base) < FLASH_PAGE_SIZE)) {
        *value = page_new[(addr - page_base) / 4U];
        return 0;
    }
    return flash_load32(addr, value);
}

int image_bootable(uint32_t *entry)
{
    uint32_t header;
    uint32_t code;

    if ((word_at(HEAD_BASE, &header) != 0) ||
        (word_at(HEAD_BASE + 4U, entry) != 0)) {
        return 0;
    }
    if (((header & BOOT_HEADER_MASK) != BOOT_HEADER_VALUE) ||
        !in_app(*entry, 4) || ((*entry & 1U) != 0U)) {
        return 0;
    }
    return (word_at(*entry & ~3UL, &code) == 0) && (code != FLASH_BLANK);
}

image_status_t image_clear(uint32_t addr, uint32_t len)
{
    uint32_t i;
    int first = flash_sector_of(addr);

    if ((len == 0U) || !in_app(addr, len)) {
        return IMAGE_RANGE;
    }
    if (flash_sectors[first].start != addr) {
        return IMAGE_ALIGN;
    }

    page_base = 0;                     /* what was collected is out of date */
    failed = 0;
    if (!changing) {
        /* Keep the first sector in RAM and take the header out of flash
         * before anything else changes */
        for (i = 0; i < HEAD_WORDS; i++) {
            if (flash_load32(HEAD_BASE + (4U * i), &head[i]) != 0) {
                head_blank();          /* it was never completed */
                break;
            }
        }
        changing = 1;
        if (flash_erase(&flash_sectors[0]) != 0) {
            failed = 1;
            return IMAGE_FLASH;
        }
    } else if (first == 0) {
        /* Again, for the case that image_commit() failed */
        if (flash_erase(&flash_sectors[0]) != 0) {
            failed = 1;
            return IMAGE_FLASH;
        }
    } else {
        /* the first sector is not in the range */
    }

    for (i = (uint32_t)first; i < FLASH_SECTORS; i++) {
        if ((flash_sectors[i].start - addr) >= len) {
            break;
        }
        if (i == 0U) {
            head_blank();              /* erased above */
        } else if (flash_erase(&flash_sectors[i]) != 0) {
            failed = 1;
            return IMAGE_FLASH;
        } else {
            /* next */
        }
    }
    return IMAGE_OK;
}

image_status_t image_write(uint32_t addr, const uint8_t *data, uint32_t len)
{
    image_status_t ret;
    uint32_t base;

    if (!changing) {
        return IMAGE_SEQUENCE;
    }
    if (!in_app(addr, len)) {
        return IMAGE_RANGE;
    }
    for (; len != 0U; len--) {
        if (IN_HEAD(addr)) {
            ((uint8_t *)head)[addr - HEAD_BASE] = *data;
        } else {
            base = addr & ~(uint32_t)(FLASH_PAGE_SIZE - 1U);
            if (base != page_base) {
                ret = image_flush();
                if (ret == IMAGE_OK) {
                    ret = page_open(base);
                }
                if (ret != IMAGE_OK) {
                    failed = 1;
                    return ret;
                }
            }
            ((uint8_t *)page_new)[addr - base] = *data;
        }
        addr++;
        data++;
    }
    return IMAGE_OK;
}

int image_read(uint32_t addr, uint8_t *data, uint32_t len)
{
    uint32_t word;

    if (!in_app(addr, len)) {
        return -1;
    }
    for (; len != 0U; len--) {
        if (word_at(addr & ~3UL, &word) != 0) {
            return -1;
        }
        *data = (uint8_t)(word >> (24U - (8U * (addr & 3U))));
        data++;
        addr++;
    }
    return 0;
}

image_status_t image_check(void)
{
    uint32_t entry;
    image_status_t ret = image_flush();

    if (ret != IMAGE_OK) {
        return ret;
    }
    if (failed) {
        return IMAGE_FLASH;
    }
    return image_bootable(&entry) ? IMAGE_OK : IMAGE_HEADER;
}

image_status_t image_commit(void)
{
    image_status_t ret = image_check();
    uint32_t offset;
    uint32_t mask;
    uint32_t i;
    const uint32_t *words;

    if ((ret != IMAGE_OK) || !changing) {
        return ret;
    }
    /* From the end, so that the page with the header is the last one */
    for (offset = HEAD_SIZE; offset != 0U; ) {
        offset -= FLASH_PAGE_SIZE;
        words = &head[offset / 4U];
        mask = 0;
        for (i = 0; i < FLASH_PAGE_WORDS; i += 2U) {
            if ((words[i] != FLASH_BLANK) || (words[i + 1U] != FLASH_BLANK)) {
                mask |= 1UL << (i / 2U);
            }
        }
        if (flash_program(HEAD_BASE + offset, words, mask) != 0) {
            failed = 1;
            return IMAGE_FLASH;
        }
    }
    changing = 0;
    return IMAGE_OK;
}

void image_abandon(void)
{
    page_base = 0;
    changing = 0;
}

int image_changing(void)
{
    return changing;
}
