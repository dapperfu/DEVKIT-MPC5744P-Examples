/*
 * flash.c - erase and program the application's flash with the C55FMC,
 * following Reference Manual Rev. 6, 32.4.1.2 and 32.4.1.3.
 */
#include "MPC5744P.h"
#include "flash.h"

/* C55FMC_MCR. Only these bits are ever written as 1: the error flags in the
 * same register are cleared by writing 1. One write changes one bit. */
#define MCR_EHV   0x00000001UL
#define MCR_ERS   0x00000004UL
#define MCR_PGM   0x00000010UL
#define MCR_PEG   0x00000200UL
#define MCR_DONE  0x00000400UL

static volatile uint32_t *lock_reg(const flash_sector_t *sector)
{
    return (sector->reg == 1U) ? &C55FMC.LOCK1.R : &C55FMC.LOCK2.R;
}

/* High voltage on, wait, check, off. mode is MCR_ERS or MCR_PGM. */
static int run(uint32_t mode)
{
    uint32_t mcr;

    C55FMC.MCR.R = mode | MCR_EHV;
    do {
        flash_busy();
        mcr = C55FMC.MCR.R;
    } while ((mcr & MCR_DONE) == 0U);
    C55FMC.MCR.R = mode;
    C55FMC.MCR.R = 0;
    return ((mcr & MCR_PEG) != 0U) ? 0 : -1;
}

int flash_erase(const flash_sector_t *sector)
{
    volatile uint32_t *lock = lock_reg(sector);
    uint32_t mask = 1UL << sector->bit;
    int ret;

    *lock &= ~mask;
    C55FMC.MCR.R = MCR_ERS;
    C55FMC.SEL0.R = 0;
    C55FMC.SEL1.R = (sector->reg == 1U) ? mask : 0U;
    C55FMC.SEL2.R = (sector->reg == 2U) ? mask : 0U;
    C55FMC.SEL3.R = 0;
    *(volatile uint32_t *)sector->start = FLASH_BLANK; /* interlock write */
    ret = run(MCR_ERS);
    C55FMC.SEL1.R = 0;
    C55FMC.SEL2.R = 0;
    *lock |= mask;
    return ret;
}

int flash_program(uint32_t page, const uint32_t data[FLASH_PAGE_WORDS],
                  uint32_t mask)
{
    volatile uint32_t *dest = (volatile uint32_t *)page;
    volatile uint32_t *lock;
    uint32_t value;
    uint32_t i;
    int sector = flash_sector_of(page);
    int ret;

    if (sector < 0) {
        return -1;
    }
    if (mask == 0U) {
        return 0;
    }

    lock = lock_reg(&flash_sectors[sector]);
    *lock &= ~(1UL << flash_sectors[sector].bit);
    C55FMC.MCR.R = MCR_PGM;
    for (i = 0; i < FLASH_PAGE_WORDS; i++) {
        if ((mask & (1UL << (i / 2U))) != 0U) {
            dest[i] = data[i];         /* the first one is the interlock write */
        }
    }
    ret = run(MCR_PGM);
    *lock |= 1UL << flash_sectors[sector].bit;

    for (i = 0; (i < FLASH_PAGE_WORDS) && (ret == 0); i++) {
        if ((mask & (1UL << (i / 2U))) != 0U) {
            if ((flash_load32(page + (4U * i), &value) != 0) ||
                (value != data[i])) {
                ret = -1;
            }
        }
    }
    return ret;
}
