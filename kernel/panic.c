/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "panic.h"
#include "printf.h"
#include "task.h"
#include "uart.h"

#include <stdarg.h>

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
void panic_halt(void)
{
    for (;;)
    {
        __asm__ volatile("wfi" ::: "memory");
    }
}

void panic_fatal(const char *format, ...)
{
    DISABLE_INTERRUPTS();

    uart_puts("\r\nPANIC: ");
    va_list va;
    va_start(va, format);
    vprintf_(format, va);
    va_end(va);
    uart_puts("\r\n");

    panic_halt();
}
