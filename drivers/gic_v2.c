/* -*- mode: c; coding:utf-8 -*- */
/**********************************************************************/
/*  OS kernel sample                                                  */
/*  Copyright 2014 Takeharu KATO                                      */
/*                                                                    */
/*  Arm Generic Interrupt Controller(PL390)                           */
/*                                                                    */
/**********************************************************************/

/**********************************************************************/
/*  armv8-bare-metal                                                  */
/*  Copyright 2018 Nienfeng Yao                                       */
/*                                                                    */
/*  Reference: ARM® Generic Interrupt Controller Architecture         */
/*      Specification GIC architecture version 3.0 and version 4.0    */
/*                                                                    */
/**********************************************************************/
/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include "board.h"
#include "exception.h"
#include "gic.h"
#include "gic_v2.h"

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
/* Initialize GIC Controller */
static void init_gicc(void)
{
    uint32_t pending_irq;

    /* Disable CPU interface */
    *REG_GIC_GICC_CTLR = GICC_CTLR_DISABLE;

    /* Set the priority level as the lowest priority */
    /* Note: Higher priority corresponds to a lower Priority field value in the GIC_PMR.
     * In addition to this, writing 255 to the GICC_PMR always sets it to the
     * largest supported priority field value.
     */
    *REG_GIC_GICC_PMR = GICC_PMR_PRIO_MIN;

    /* Handle all of interrupts in a single group */
    *REG_GIC_GICC_BPR = GICC_BPR_NO_GROUP;

    /* Clear all of the active interrupts */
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

    /* Enable CPU interface */
    *REG_GIC_GICC_CTLR = GICC_CTLR_ENABLE;
}

static void init_gicd(void)
{
    int32_t i, regs_nr;

    /* Disable distributor */
    *REG_GIC_GICD_CTLR = GIC_GICD_CTLR_DISABLE;

    /* Disable all IRQs */
    regs_nr = (GIC_INT_MAX + GIC_GICD_INT_PER_REG - 1) / GIC_GICD_INT_PER_REG;
    for (i = 0; regs_nr > i; ++i)
        *REG_GIC_GICD_ICENABLER(i) = ~((uint32_t)(0));

    /* Clear all pending IRQs */
    regs_nr = (GIC_INT_MAX + GIC_GICD_INT_PER_REG - 1) / GIC_GICD_INT_PER_REG;
    for (i = 0; regs_nr > i; ++i)
        *REG_GIC_GICD_ICPENDR(i) = ~((uint32_t)(0));

    /* Set all of interrupt priorities as the lowest priority */
    regs_nr = (GIC_INT_MAX + GIC_GICD_IPRIORITY_PER_REG - 1) / GIC_GICD_IPRIORITY_PER_REG;
    for (i = 0; regs_nr > i; i++)
        *REG_GIC_GICD_IPRIORITYR(i) = ~((uint32_t)(0));

    /* Set target of all of shared peripherals to processor 0 */
    for (i = GIC_INTNO_SPI0 / GIC_GICD_ITARGETSR_PER_REG;
         ((GIC_INT_MAX + (GIC_GICD_ITARGETSR_PER_REG - 1)) / GIC_GICD_ITARGETSR_PER_REG) > i; ++i)
        *REG_GIC_GICD_ITARGETSR(i) = (uint32_t)GIC_GICD_ITARGETSR_CORE0_TARGET_BMAP;

    /* Set trigger type for all peripheral interrupts level triggered */
    for (i = GIC_INTNO_PPI0 / GIC_GICD_ICFGR_PER_REG;
         (GIC_INT_MAX + (GIC_GICD_ICFGR_PER_REG - 1)) / GIC_GICD_ICFGR_PER_REG > i; ++i)
        *REG_GIC_GICD_ICFGR(i) = GIC_GICD_ICFGR_LEVEL;

    /* Enable distributor */
    *REG_GIC_GICD_CTLR = GIC_GICD_CTLR_ENABLE;
}

/** Disable IRQ
    @param[in] irq IRQ number
 */
void gicd_disable_int(irq_no irq)
{
    *REG_GIC_GICD_ICENABLER((irq / GIC_GICD_ICENABLER_PER_REG)) =
        1U << (irq % GIC_GICD_ICENABLER_PER_REG);
}

/** Enable IRQ
    @param[in] irq IRQ number
 */
void gicd_enable_int(irq_no irq)
{
    *REG_GIC_GICD_ISENABLER((irq / GIC_GICD_ISENABLER_PER_REG)) =
        1U << (irq % GIC_GICD_ISENABLER_PER_REG);
}

/** Clear a pending interrupt
    @param[in] irq IRQ number
 */
void gicd_clear_pending(irq_no irq)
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
static void gicd_set_target(irq_no irq, uint32_t p)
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
static void gicd_set_priority(irq_no irq, uint32_t prio)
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
static void gicd_config(irq_no irq, unsigned int config)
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

/* Initialize GICv2 IRQ controller.
 * RyanYao: 2018/07/20
 *    Assumes the current access is security because GICD_CTLR.DS is 0b0 and
 *    we can access it.
 */
void gic_initialize(void)
{
    init_gicd();
    init_gicc();
    gicd_config(TIMER_IRQ, GIC_GICD_ICFGR_LEVEL);
    gicd_set_priority(TIMER_IRQ, 0xF0U); /* Low priority, above priority mask */
    gicd_set_target(TIMER_IRQ, 0x1);     /* processor 0 */
    gicd_clear_pending(TIMER_IRQ);
    gicd_enable_int(TIMER_IRQ);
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
