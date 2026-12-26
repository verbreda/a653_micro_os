/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "uart.h"
#include "board.h"
#include "task.h"

/* ==========================================================================
 * VARIABLES
 * ========================================================================== */
static volatile unsigned int *const UART0DR = (unsigned int *)QEMU_VIRT_UART0_DR;
static volatile unsigned int *const UART0FR = (unsigned int *)QEMU_VIRT_UART0_FR;

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
uint64_t uart_lock(void)
{
    uint64_t daif;
    __asm__ volatile("mrs %0, daif" : "=r"(daif)::"memory");
    DISABLE_INTERRUPTS();
    return daif;
}

void uart_unlock(uint64_t state)
{
    if ((state & (1ULL << 7)) == 0ULL)
    {
        ENABLE_INTERRUPTS();
    }
}

bool uart_try_getc(char *c)
{
    if (c == NULL)
    {
        return false;
    }

    /* FR.RXFE (bit 4) is set when the receive FIFO is empty. */
    if (((*UART0FR) & (1U << 4)) != 0U)
    {
        return false;
    }

    *c = (char)(*UART0DR & 0xFFU);
    return true;
}

static void uart_putc_unlocked(char c)
{
    /* Wait for UART to become ready to transmit. */
    while ((*UART0FR) & (1 << 5))
    {
    }
    *UART0DR = c; /* Transmit char. */
}

void _putchar(char c)
{
    uart_putc(c);
}

int _write(int file, const char *ptr, int len)
{
    if ((file != 1) && (file != 2))
    {
        return len;
    }

    uint64_t state = uart_lock();
    for (int i = 0; i < len; i++)
    {
        uart_putc_unlocked(ptr[i]);
    }
    uart_unlock(state);

    return len;
}

void uart_putc(const char c)
{
    uint64_t state = uart_lock();
    uart_putc_unlocked(c);
    uart_unlock(state);
}

void uart_puthex(uint64_t n)
{
    const char *hexdigits = "0123456789ABCDEF";
    uint64_t state = uart_lock();

    uart_putc_unlocked('0');
    uart_putc_unlocked('x');
    for (int i = 60; i >= 0; i -= 4)
    {
        uart_putc_unlocked(hexdigits[(n >> i) & 0xf]);
        if (i == 32)
        {
            uart_putc_unlocked(' ');
        }
    }

    uart_unlock(state);
}

void uart_puts(const char *s)
{
    if (s == NULL)
    {
        return;
    }

    uint64_t state = uart_lock();
    for (int i = 0; s[i] != '\0'; i++)
    {
        uart_putc_unlocked((char)s[i]);
    }
    uart_unlock(state);
}
