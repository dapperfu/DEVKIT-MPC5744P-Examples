/*
 * fmt.h - Text output on the serial port, without the C library.
 */
#ifndef FMT_H_
#define FMT_H_

#include <stdint.h>

/* Write a string */
void fmt_str(const char *str);
/* Write a string, then spaces up to width characters */
void fmt_str_pad(const char *str, uint32_t width);
/* Write a number in decimal, right-aligned in width characters */
void fmt_dec(uint64_t value, uint32_t width);
/* Write "0x" and eight hexadecimal digits */
void fmt_hex32(uint32_t value);
/* End the line (carriage return, line feed) */
void fmt_newline(void);

#endif /* FMT_H_ */
