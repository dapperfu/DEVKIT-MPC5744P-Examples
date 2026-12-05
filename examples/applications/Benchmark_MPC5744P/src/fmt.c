/*
 * fmt.c - Text output on the serial port, without the C library.
 */
#include "fmt.h"
#include "board.h"

#define DEC_DIGITS_MAX  20U     /* digits of 2^64 - 1 */
#define HEX_DIGITS      8U

static const char hex_digit[16] =
{
    '0', '1', '2', '3', '4', '5', '6', '7',
    '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'
};

static void fmt_spaces(uint32_t count)
{
    uint32_t i;

    for (i = 0U; i < count; i++)
    {
        uart_putc(' ');
    }
}

void fmt_str(const char *str)
{
    uint32_t i = 0U;

    while (str[i] != '\0')
    {
        uart_putc(str[i]);
        i++;
    }
}

void fmt_str_pad(const char *str, uint32_t width)
{
    uint32_t length = 0U;

    while (str[length] != '\0')
    {
        uart_putc(str[length]);
        length++;
    }
    if (length < width)
    {
        fmt_spaces(width - length);
    }
}

void fmt_dec(uint64_t value, uint32_t width)
{
    char digits[DEC_DIGITS_MAX];
    uint32_t count = 0U;
    uint64_t rest = value;

    do
    {
        digits[count] = hex_digit[(uint32_t)(rest % 10U)];
        rest /= 10U;
        count++;
    } while (rest != 0U);

    if (count < width)
    {
        fmt_spaces(width - count);
    }
    while (count > 0U)
    {
        count--;
        uart_putc(digits[count]);
    }
}

void fmt_hex32(uint32_t value)
{
    uint32_t i;
    uint32_t shift = 4U * HEX_DIGITS;

    fmt_str("0x");
    for (i = 0U; i < HEX_DIGITS; i++)
    {
        shift -= 4U;
        uart_putc(hex_digit[(value >> shift) & 0xFU]);
    }
}

void fmt_newline(void)
{
    uart_putc('\r');
    uart_putc('\n');
}
