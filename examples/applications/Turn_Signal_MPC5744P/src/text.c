/*
 * text.c - build a line of text without the C library's printf.
 */
#include "text.h"

char *text_str(char *p, const char *str)
{
    while (*str != '\0') {
        *p++ = *str++;
    }
    return p;
}

char *text_uint(char *p, uint32_t value)
{
    char digits[10];
    uint32_t n = 0;

    do {
        digits[n++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);

    while (n > 0U) {
        *p++ = digits[--n];
    }
    return p;
}
