/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include "board.h"
#include "config.h"
#include "exception.h"
#include "gic.h"
#include "gic_v2.h"

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
/* Initialize GIC Controller */
static void gic_v2_init_cpu_interface(void)
{
    uint32_t pending_irq;

    /* Disable CPU interface while configuring. */
    *REG_GIC_GICC_CTLR = GICC_CTLR_DISABLE;

    /* Accept interrupts at all priority levels by default. */
    *REG_GIC_GICC_PMR = CONFIG_GIC_PRIORITY_MASK_DEFAULT;

    /* Binary point 0: no preemption grouping in this minimal setup. */
    *REG_GIC_GICC_BPR = GICC_BPR_NO_GROUP;

    /* Drain any pending/active interrupt acknowledges before enabling. */
    for (;;)
    {
        uint32_t iar = *REG_GIC_GICC_IAR;
        pending_irq = iar & GICC_IAR_INTR_IDMASK;
        if (pending_irq == GICC_IAR_SPURIOUS_INTR)
        {
            break;
        }
        *REG_GIC_GICC_EOIR = pending_irq;
    }

    /* Enable CPU interface (Group 0). */
    *REG_GIC_GICC_CTLR = GICC_CTLR_ENABLE;
}

static void gic_v2_init_distributor(void)
{
    int32_t i, regs_nr;

    /* Disable distributor while configuring. */
    *REG_GIC_GICD_CTLR = GIC_GICD_CTLR_DISABLE;

    /* Disable all IRQs. */
    regs_nr = (GIC_INT_MAX + GIC_GICD_INT_PER_REG - 1) / GIC_GICD_INT_PER_REG;
    for (i = 0; regs_nr > i; ++i)
    {
        *REG_GIC_GICD_ICENABLER(i) = ~((uint32_t)(0));
    }

    /* Clear pending state for SPIs/PPIs we may configure. */
    regs_nr = (GIC_INT_MAX + GIC_GICD_INT_PER_REG - 1) / GIC_GICD_INT_PER_REG;
    for (i = 0; regs_nr > i; ++i)
    {
        *REG_GIC_GICD_ICPENDR(i) = ~((uint32_t)(0));
    }

    /* Set all interrupt priorities to lowest (highest numeric value). */
    regs_nr = (GIC_INT_MAX + GIC_GICD_IPRIORITY_PER_REG - 1) / GIC_GICD_IPRIORITY_PER_REG;
    for (i = 0; regs_nr > i; i++)
    {
        *REG_GIC_GICD_IPRIORITYR(i) = ~((uint32_t)(0));
    }

    /* Set target of shared peripherals (SPIs) to CPU interface 0. */
    for (i = GIC_INTNO_SPI0 / GIC_GICD_ITARGETSR_PER_REG;
         ((GIC_INT_MAX + (GIC_GICD_ITARGETSR_PER_REG - 1)) / GIC_GICD_ITARGETSR_PER_REG) > i; ++i)
    {
        *REG_GIC_GICD_ITARGETSR(i) = (uint32_t)GIC_GICD_ITARGETSR_CORE0_TARGET_BMAP;
    }

    /* Configure SPI trigger type as level-sensitive. PPI config is banked/RO on
     * some implementations and is configured per-interrupt where needed. */
    for (i = GIC_INTNO_SPI0 / GIC_GICD_ICFGR_PER_REG;
         (GIC_INT_MAX + (GIC_GICD_ICFGR_PER_REG - 1)) / GIC_GICD_ICFGR_PER_REG > i; ++i)
    {
        *REG_GIC_GICD_ICFGR(i) = GIC_GICD_ICFGR_LEVEL;
    }

    /* Enable distributor. */
    *REG_GIC_GICD_CTLR = GIC_GICD_CTLR_ENABLE;
}

/** Disable IRQ
    @param[in] irq IRQ number
 */
void gic_disable_int(irq_no irq)
{
    *REG_GIC_GICD_ICENABLER((irq / GIC_GICD_ICENABLER_PER_REG)) =
        1U << (irq % GIC_GICD_ICENABLER_PER_REG);
}

/** Enable IRQ
    @param[in] irq IRQ number
 */
void gic_enable_int(irq_no irq)
{
    *REG_GIC_GICD_ISENABLER((irq / GIC_GICD_ISENABLER_PER_REG)) =
        1U << (irq % GIC_GICD_ISENABLER_PER_REG);
}

/** Clear a pending interrupt
    @param[in] irq IRQ number
 */
void gic_clear_pending(irq_no irq)
{
    *REG_GIC_GICD_ICPENDR((irq / GIC_GICD_ICPENDR_PER_REG)) = 1U
                                                              << (irq % GIC_GICD_ICPENDR_PER_REG);
}

/** Set an interrupt target processor
    @param[in] irq IRQ number
    @param[in] p   Target processor mask
    0x1 processor 0
    0x2 processor 1
    0x4 processor 2
    0x8 processor 3
 */
static void gic_v2_set_target(irq_no irq, uint32_t p)
{
    uint32_t shift;
    uint32_t reg;

    shift = (irq % GIC_GICD_ITARGETSR_PER_REG) * GIC_GICD_ITARGETSR_SIZE_PER_REG;

    reg = *REG_GIC_GICD_ITARGETSR(irq / GIC_GICD_ITARGETSR_PER_REG);
    reg &= ~(((uint32_t)(0xff)) << shift);
    reg |= (p << shift);
    *REG_GIC_GICD_ITARGETSR(irq / GIC_GICD_ITARGETSR_PER_REG) = reg;
}

/** Set an interrupt priority
    @param[in] irq  IRQ number
    @param[in] prio Interrupt priority in Arm specific expression
 */
static void gic_v2_set_priority(irq_no irq, uint32_t prio)
{
    uint32_t shift;
    uint32_t reg;

    shift = (irq % GIC_GICD_IPRIORITY_PER_REG) * GIC_GICD_IPRIORITY_SIZE_PER_REG;
    reg = *REG_GIC_GICD_IPRIORITYR(irq / GIC_GICD_IPRIORITY_PER_REG);
    reg &= ~(((uint32_t)(0xff)) << shift);
    reg |= (prio << shift);
    *REG_GIC_GICD_IPRIORITYR(irq / GIC_GICD_IPRIORITY_PER_REG) = reg;
}

/** Configure IRQ
    @param[in] irq     IRQ number
    @param[in] config  Configuration value for GICD_ICFGR
 */
static void gic_v2_config(irq_no irq, unsigned int config)
{
    uint32_t shift;
    uint32_t reg;

    shift = (irq % GIC_GICD_ICFGR_PER_REG) *
            GIC_GICD_ICFGR_SIZE_PER_REG; /* GICD_ICFGR has 16 fields, each field has 2bits. */

    reg = *REG_GIC_GICD_ICFGR(irq / GIC_GICD_ICFGR_PER_REG);

    reg &= ~(((uint32_t)(0x03)) << shift); /* Clear the field */
    reg |= (((uint32_t)config) << shift);  /* Set the value to the field correponding to irq */
    *REG_GIC_GICD_ICFGR(irq / GIC_GICD_ICFGR_PER_REG) = reg;
}

/** Send End of Interrupt to IRQ line for GIC
    @param[in] irq     IRQ number
 */
void gic_eoi(irq_no irq)
{
    *REG_GIC_GICC_EOIR = (uint32_t)irq;
}

/* Initialize GICv2 IRQ controller for QEMU virt.
 * Assumes non-secure Group 0 access is available in the current environment.
 */
void gic_initialize(void)
{
    gic_v2_init_distributor();
    gic_v2_init_cpu_interface();
    gic_v2_config(TIMER_IRQ, GIC_GICD_ICFGR_LEVEL);
    gic_v2_set_priority(TIMER_IRQ, CONFIG_GIC_TIMER_PRIORITY);
    gic_v2_set_target(TIMER_IRQ, 0x1U); /* processor 0 */
    gic_clear_pending(TIMER_IRQ);
    gic_enable_int(TIMER_IRQ);
}

/** Acknowledge the next pending IRQ from the CPU interface.
    @param[out] irqp Acknowledged IRQ number
 */
int gic_find_pending_irq(irq_no *irqp)
{
    uint32_t iar = *REG_GIC_GICC_IAR;
    irq_no id = (irq_no)(iar & GICC_IAR_INTR_IDMASK);

    if (id == (irq_no)GICC_IAR_SPURIOUS_INTR)
    {
        return IRQ_NOT_FOUND;
    }

    *irqp = id;
    return IRQ_FOUND;
}

void gic_set_priority_mask(uint32_t mask)
{
    *REG_GIC_GICC_PMR = (uint32_t)(mask & 0xFFU);
    __asm__ volatile("dsb sy" ::: "memory");
    __asm__ volatile("isb" ::: "memory");
}

uint32_t gic_get_priority_mask(void)
{
    return (uint32_t)(*REG_GIC_GICC_PMR & 0xFFU);
}
