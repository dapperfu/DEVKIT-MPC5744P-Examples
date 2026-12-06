/*
 * hw_reg.h - Memory-mapped registers of the MPC5744P used by the benchmark.
 *
 * Addresses and bit positions are those of NXP's MPC5744P.h header and the
 * MPC5744P Reference Manual. Only the registers the benchmark needs are
 * listed.
 *
 * MISRA C:2012 deviation, Rule 11.4 (advisory): reg8_write(), reg32_read()
 * and reg32_write() convert an integer to a pointer. A memory-mapped register
 * has no other access in C. The conversions are confined to these three
 * functions, and every address passed to them is a constant of this file.
 * Each conversion carries a suppression for cppcheck's MISRA addon
 * (cppcheck --addon=misra --inline-suppr).
 */
#ifndef HW_REG_H_
#define HW_REG_H_

#include <stdint.h>

/* MC_ME: mode entry module */
#define MC_ME_GS            0xFFFB8000UL  /* global status */
#define MC_ME_MCTL          0xFFFB8004UL  /* mode control */
#define MC_ME_DRUN_MC       0xFFFB802CUL  /* DRUN mode configuration */
#define MC_ME_RUN_PC0       0xFFFB8080UL  /* run peripheral configuration 0 */
#define MC_ME_RUN_PC1       0xFFFB8084UL  /* run peripheral configuration 1 */
#define MC_ME_PCTL30        0xFFFB80DEUL  /* PIT_0 peripheral control (8 bit) */
#define MC_ME_PCTL91        0xFFFB811BUL  /* LINFlexD_1 peripheral control (8 bit) */

#define MC_ME_GS_S_MTRANS   0x08000000UL  /* mode transition in progress */

/* MC_CGM: clock generation module */
#define MC_CGM_SC_DC0       0xFFFB07E8UL  /* system clock divider 0 (PBRIDGE) */
#define MC_CGM_AC3_SC       0xFFFB0860UL  /* auxiliary clock 3 select (PLL0 input) */
#define MC_CGM_AC4_SC       0xFFFB0880UL  /* auxiliary clock 4 select (PLL1 input) */

/* PLLDIG: dual PLL */
#define PLLDIG_PLL0DV       0xFFFB0108UL  /* PLL0 dividers */
#define PLLDIG_PLL1DV       0xFFFB0128UL  /* PLL1 dividers */

/* SIUL2: pin multiplexing */
#define SIUL2_MSCR_PD9      0xFFFC0324UL  /* MSCR[57]: PD9, LIN1_TXD */
#define SIUL2_MSCR_PD12     0xFFFC0330UL  /* MSCR[60]: PD12, LIN1_RXD */
#define SIUL2_IMCR166       0xFFFC0CD8UL  /* IMCR[166]: LIN1_RXD input select */

/* LINFlexD_1: the OpenSDA virtual serial port */
#define LINFLEXD1_LINCR1    0xFFE90000UL  /* LIN control 1 */
#define LINFLEXD1_LINSR     0xFFE90008UL  /* LIN status */
#define LINFLEXD1_UARTCR    0xFFE90010UL  /* UART mode control */
#define LINFLEXD1_UARTSR    0xFFE90014UL  /* UART mode status */
#define LINFLEXD1_LINFBRR   0xFFE90024UL  /* fractional baud rate */
#define LINFLEXD1_LINIBRR   0xFFE90028UL  /* integer baud rate */
#define LINFLEXD1_BDRL      0xFFE90038UL  /* buffer data, least significant */

/* PIT_0: periodic interrupt timer */
#define PIT0_MCR            0xFFF84000UL  /* module control */
#define PIT0_LDVAL0         0xFFF84100UL  /* channel 0 load value */
#define PIT0_CVAL0          0xFFF84104UL  /* channel 0 current value */
#define PIT0_TCTRL0         0xFFF84108UL  /* channel 0 control */

static inline void reg8_write(uint32_t address, uint8_t value)
{
    /* cppcheck-suppress misra-c2012-11.4 ; deviation, see the top of this file */
    *((volatile uint8_t *)address) = value;
}

static inline uint32_t reg32_read(uint32_t address)
{
    /* cppcheck-suppress misra-c2012-11.4 ; deviation, see the top of this file */
    return *((volatile const uint32_t *)address);
}

static inline void reg32_write(uint32_t address, uint32_t value)
{
    /* cppcheck-suppress misra-c2012-11.4 ; deviation, see the top of this file */
    *((volatile uint32_t *)address) = value;
}

#endif /* HW_REG_H_ */
