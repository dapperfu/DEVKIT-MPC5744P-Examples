/*
 * text.h - build a line of text without the C library's printf.
 */
#ifndef TEXT_H_
#define TEXT_H_

#include <stdint.h>

/* Append a string, or an unsigned decimal number, at p. Both return the
 * new end of the text; they do not write a terminating zero. */
char *text_str(char *p, const char *str);
char *text_uint(char *p, uint32_t value);

#endif /* TEXT_H_ */
