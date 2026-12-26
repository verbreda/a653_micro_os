/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "exception.h"
#include "uart.h"
#include "board.h"
#include "gic.h"
#include "timer.h"

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
void IRQInterrupt(void)
{
    irq_no irq;
    int rc = gic_find_pending_irq(&irq);

    if (rc == IRQ_FOUND)
    {
        if (irq == TIMER_IRQ)
        {
            timer_handler();
        }

        /* Complete the interrupt in the CPU interface. */
        gic_eoi(irq);
    }
}

void FIQInterrupt(void)
{
    uart_puts("FIQ Interrupt\r\n");
    for (;;)
    {
        /* Idle the CPU after reporting the fatal FIQ. */
        __asm__ volatile("wfi");
    }
}

void SynchronousInterrupt(void)
{
    uart_puts("Synchronous Interrupt\r\n");
    for (;;)
    {
        /* Idle the CPU after reporting the fatal synchronous fault. */
        __asm__ volatile("wfi");
    }
}

void SErrorInterrupt(void)
{
    uart_puts("SError Interrupt\r\n");
    for (;;)
    {
        /* Idle the CPU after reporting the fatal SError. */
        __asm__ volatile("wfi");
    }
}
