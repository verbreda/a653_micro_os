#include "exception.h"
#include "uart.h"

#include "board.h"
#include "gic_v3.h"
#include "timer.h"

void IRQInterrupt(void)
{
	irq_no irq;
	int rc;
	rc = gic_v3_find_pending_irq(&irq);
	if ( rc == IRQ_FOUND )  
    {
        gicd_disable_int(irq);			/* Mask this irq */
        gic_v3_eoi(irq);				/* Send EOI for this irq line */
        if(irq == TIMER_IRQ)
        {
            timer_handler();
        }
        else
        {
            static volatile int bob=3;
            bob+=3;
        }
        gicd_enable_int(irq);			/* unmask this irq line */
    }
    else
    {
        static volatile int bob2=3;
            bob2+=3;
    }
}


void FIQInterrupt(void)
{
    uart_puts("FIQ Interrupt");
}

void SynchronousInterrupt(void)
{
    uart_puts("Synq Interrupt");
}

void SErrorInterrupt(void)
{
    uart_puts("SError Interrupt");
}