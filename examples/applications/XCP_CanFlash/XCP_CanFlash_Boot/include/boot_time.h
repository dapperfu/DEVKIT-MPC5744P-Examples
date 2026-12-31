/*
 * boot_time.h - the bootloader's 10 ms tick, polled, on PIT_0 channel 0.
 */
#ifndef BOOT_TIME_H_
#define BOOT_TIME_H_

void boot_time_init(void);

/* The tick itself is led_ticks() (../include/led.h), the name by which can.c
 * knows it. Call it at least once in 100 s. */

#endif /* BOOT_TIME_H_ */
