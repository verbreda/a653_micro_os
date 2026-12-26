/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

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
static void exception_panic_with_info(const char *name)
{
    panic_fatal("%s: ESR_EL1=0x%llx ELR_EL1=0x%llx FAR_EL1=0x%llx SPSR_EL1=0x%llx task=%s", name,
                (unsigned long long)aarch64_get_esr_el1(),
                (unsigned long long)aarch64_get_elr_el1(),
                (unsigned long long)aarch64_get_far_el1(),
                (unsigned long long)aarch64_get_spsr_el1(), sched_current_task_name());
}

void exception_irq(void)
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

void exception_fiq(void)
{
    exception_panic_with_info("FIQ exception");
}

void exception_synchronous(void)
{
    exception_panic_with_info("Synchronous exception");
}

void exception_serror(void)
{
    exception_panic_with_info("SError exception");
}
