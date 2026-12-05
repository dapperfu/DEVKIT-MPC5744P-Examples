/*
 * board.h - Clock, serial port and timer of the DEVKIT-MPC5744P as the
 * benchmark uses them, and the two functions written in assembly.
 */
#ifndef BOARD_H_
#define BOARD_H_

#include <stdint.h>

/* The timer counts PBRIDGE clock cycles: 160 MHz system clock / 4 */
#define TIMER_HZ            40000000UL
#define TIMER_TICKS_PER_MS  (TIMER_HZ / 1000UL)
#define TIMER_TICKS_PER_US  (TIMER_HZ / 1000000UL)
#define TIMER_PS_PER_TICK   (1000000000000ULL / TIMER_HZ)

/* System clock 160 MHz from the 40 MHz crystal; clocks to PIT_0 and LINFlexD_1 */
void clock_init(void);

/* LINFlexD_1 as UART: 19200 baud, 8 data bits, no parity, 1 stop bit */
void uart_init(void);
void uart_putc(char c);

/* PIT_0 channel 0 as a free-running counter */
void timer_init(void);
/* Ticks since timer_init(), modulo 2^32 (107 s). Counts up. */
uint32_t timer_now(void);

/*
 * asm/cpu.S: set MSR[SPE]. The e200 cores with SPE raise an exception on
 * an embedded floating-point or SPE instruction while the bit is clear. On
 * the e200z4251n3 of the MPC5744P the bit has no effect.
 */
void cpu_enable_spe(void);

#endif /* BOARD_H_ */
