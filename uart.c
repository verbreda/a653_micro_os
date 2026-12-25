#include "uart.h"

volatile unsigned int *const UART0DR = (unsigned int *)0x09000000;
volatile unsigned int *const UART0FR = (unsigned int *)0x09000018;

void _putchar(char c)
{
    uart_putc(c);
}

int _write(int file, const char *ptr, int len)
{
    int count = len;

    if ((file == 1) || (file == 2))
    {
        while (count > 0)
        {
            uart_putc(*ptr);
            ++ptr;
            --count;
        }
    }

    return len;
}

void uart_putc(const char c)
{
    /* Wait for UART to become ready to transmit. */
    while ((*UART0FR) & (1 << 5))
    {
    }
    *UART0DR = c; /* Transmit char. */
}

void uart_puthex(uint64_t n)
{
    const char *hexdigits = "0123456789ABCDEF";

    uart_putc('0');
    uart_putc('x');
    for (int i = 60; i >= 0; i -= 4)
    {
        uart_putc(hexdigits[(n >> i) & 0xf]);
        if (i == 32)
            uart_putc(' ');
    }
}

void uart_puts(const char *s)
{
    for (int i = 0; s[i] != '\0'; i++)
        uart_putc((unsigned char)s[i]);
}
