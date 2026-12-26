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
void halt(void)
{
    for (;;)
    {
        __asm__ volatile("wfi" ::: "memory");
    }
}

void panic(const char *format, ...)
{
    DISABLE_INTERRUPTS();

    uart_puts("\r\nPANIC: ");
    va_list va;
    va_start(va, format);
    vprintf_(format, va);
    va_end(va);
    uart_puts("\r\n");

    halt();
}
