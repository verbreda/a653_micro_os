/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "exception.h"
#include "aarch64.h"
#include "board.h"
#include "gic.h"
#include "panic.h"
#include "sched.h"
#include "timer.h"

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
static void PanicWithExceptionInfo(const char *name)
{
    panic("%s: ESR_EL1=0x%llx ELR_EL1=0x%llx FAR_EL1=0x%llx SPSR_EL1=0x%llx task=%s", name,
          (unsigned long long)raw_read_esr_el1(), (unsigned long long)raw_read_elr_el1(),
          (unsigned long long)raw_read_far_el1(), (unsigned long long)raw_read_spsr_el1(),
          SchedulerCurrentTaskName());
}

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
    PanicWithExceptionInfo("FIQ exception");
}

void SynchronousInterrupt(void)
{
    PanicWithExceptionInfo("Synchronous exception");
}

void SErrorInterrupt(void)
{
    PanicWithExceptionInfo("SError exception");
}
