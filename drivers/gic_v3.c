/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/*
 * gic_v3.c - ARM GICv3 driver for a653_micro_os (QEMU virt layout)
 *
 * GICv3 splits the interrupt controller into:
 *   - Distributor (GICD) for shared peripheral interrupts (SPIs)
 *   - Per-CPU Redistributors (GICR) for SGIs/PPIs, including the timer PPI
 *   - CPU interface accessed through ICC_*_EL1 system registers
 *
 * This driver configures CPU0's redistributor and uses system-register
 * access for interrupt acknowledgment (ICC_IAR1_EL1) and completion
 * (ICC_EOIR1_EL1). GICv3 uses 64-bit distributor control writes and requires
 * waiting for GICD_CTLR.RWP after enabling affinity routing/group enables.
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include "board.h"
#include "config.h"
#include "exception.h"
#include "gic.h"
#include "gic_v3.h"

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
static inline uint32_t gic_mmio_read32(uintptr_t address)
{
    return *(volatile uint32_t *)address;
}

static inline void gic_mmio_write32(uintptr_t address, uint32_t value)
{
    *(volatile uint32_t *)address = value;
}

static inline uint8_t gic_mmio_read8(uintptr_t address)
{
    return *(volatile uint8_t *)address;
}

static inline void gic_mmio_write8(uintptr_t address, uint8_t value)
{
    *(volatile uint8_t *)address = value;
}

static uintptr_t gic_v3_redistributor_base(void)
{
    return (uintptr_t)(GICV3_GICR_BASE + (GICV3_CPU_INDEX * GICV3_GICR_STRIDE));
}

static uintptr_t gic_v3_sgi_base(void)
{
    return gic_v3_redistributor_base() + GICV3_GICR_SGI_OFFSET;
}

static void gic_v3_distributor_wait_rwp(void)
{
    while (gic_mmio_read32((uintptr_t)GICV3_GICD_BASE + GICV3_GICD_CTLR_OFFSET) &
           GICV3_GICD_CTLR_RWP)
    {
    }
}

static void gic_v3_wake_redistributor(void)
{
    uintptr_t waker = gic_v3_redistributor_base() + GICV3_GICR_WAKER_OFFSET;
    uint32_t value = gic_mmio_read32(waker);

    value &= ~GICV3_GICR_WAKER_PROCESSOR_SLEEP;
    gic_mmio_write32(waker, value);

    while (gic_mmio_read32(waker) & GICV3_GICR_WAKER_CHILDREN_ASLEEP)
    {
    }
}

static void gic_v3_cpu_interface_init(void)
{
    uint64_t sre;

    __asm__ volatile("mrs %0, ICC_SRE_EL1" : "=r"(sre));
    sre |= 1ULL; /* ICC_SRE_EL1.SRE = 1: enable EL1 system-register access. */
    __asm__ volatile("msr ICC_SRE_EL1, %0" ::"r"(sre) : "memory");
    __asm__ volatile("isb" ::: "memory");

    __asm__ volatile("msr ICC_PMR_EL1, %0" ::"r"((uint64_t)CONFIG_GIC_PRIORITY_MASK_DEFAULT)
                     : "memory");
    __asm__ volatile("msr ICC_BPR1_EL1, %0" ::"r"((uint64_t)0) : "memory");
    __asm__ volatile("msr ICC_IGRPEN1_EL1, %0" ::"r"((uint64_t)1) : "memory");
    __asm__ volatile("isb" ::: "memory");
}

static void gic_v3_distributor_init(void)
{
    uintptr_t gicd = (uintptr_t)GICV3_GICD_BASE;
    uint32_t ctlr = gic_mmio_read32(gicd + GICV3_GICD_CTLR_OFFSET);

    /* Disable interrupt groups while configuring affinity routing. */
    ctlr &= ~(GICV3_GICD_CTLR_ENABLE_GRP0 | GICV3_GICD_CTLR_ENABLE_GRP1NS |
              GICV3_GICD_CTLR_ENABLE_GRP1S);
    gic_mmio_write32(gicd + GICV3_GICD_CTLR_OFFSET, ctlr);
    gic_v3_distributor_wait_rwp();

    /* Enable affinity routing for non-secure accesses. */
    ctlr |= GICV3_GICD_CTLR_ARE_NS;
    gic_mmio_write32(gicd + GICV3_GICD_CTLR_OFFSET, ctlr);
    gic_v3_distributor_wait_rwp();

    /* Enable Group 1 non-secure interrupts. */
    ctlr |= GICV3_GICD_CTLR_ENABLE_GRP1NS;
    gic_mmio_write32(gicd + GICV3_GICD_CTLR_OFFSET, ctlr);
    gic_v3_distributor_wait_rwp();

    __asm__ volatile("dsb sy" ::: "memory");
}

static void gic_v3_redistributor_init(void)
{
    uintptr_t sgi = gic_v3_sgi_base();
    uint32_t cfg;
    uint32_t shift;

    /* Disable and clear all SGIs/PPIs on this CPU, then assign Group 1 NS. */
    gic_mmio_write32(sgi + GICV3_GICR_ICENABLER0_OFFSET, 0xFFFFFFFFU);
    gic_mmio_write32(sgi + GICV3_GICR_ICPENDR0_OFFSET, 0xFFFFFFFFU);
    gic_mmio_write32(sgi + GICV3_GICR_IGROUPR0_OFFSET, 0xFFFFFFFFU);

    /* Set the timer PPI priority (higher numeric value = lower priority). */
    gic_mmio_write8(sgi + GICV3_GICR_IPRIORITYR0_OFFSET + TIMER_IRQ,
                    (uint8_t)CONFIG_GIC_TIMER_PRIORITY);

    /* Configure the timer PPI as level-sensitive (ICFGR1 covers PPIs 16-31). */
    shift = (uint32_t)(TIMER_IRQ - 16) * 2U;
    cfg = gic_mmio_read32(sgi + GICV3_GICR_ICFGR1_OFFSET);
    cfg &= ~(3U << shift);
    gic_mmio_write32(sgi + GICV3_GICR_ICFGR1_OFFSET, cfg);

    __asm__ volatile("dsb sy" ::: "memory");

    /* Enable the timer PPI in the redistributor. */
    gic_mmio_write32(sgi + GICV3_GICR_ISENABLER0_OFFSET, (1U << TIMER_IRQ));
    __asm__ volatile("dsb sy" ::: "memory");
}

static void gic_v3_configure_ppi(irq_no irq, uint32_t enable, uint32_t clear_pending)
{
    uintptr_t sgi = gic_v3_sgi_base();
    uint32_t mask = 1U << (uint32_t)irq;

    if (clear_pending)
    {
        gic_mmio_write32(sgi + GICV3_GICR_ICPENDR0_OFFSET, mask);
    }
    if (enable)
    {
        gic_mmio_write32(sgi + GICV3_GICR_ISENABLER0_OFFSET, mask);
    }
    else
    {
        gic_mmio_write32(sgi + GICV3_GICR_ICENABLER0_OFFSET, mask);
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

void gic_initialize(void)
{
    gic_v3_distributor_init();
    gic_v3_wake_redistributor();
    gic_v3_redistributor_init();
    gic_v3_cpu_interface_init();

    __asm__ volatile("dsb sy" ::: "memory");
    __asm__ volatile("isb" ::: "memory");
}

int gic_find_pending_irq(irq_no *irqp)
{
    uint64_t iar;
    irq_no id;

    __asm__ volatile("mrs %0, ICC_IAR1_EL1" : "=r"(iar) : : "memory");
    id = (irq_no)((uint32_t)iar & GICV3_IAR_INTID_MASK);

    if (id == (irq_no)GICV3_SPURIOUS_INTID)
    {
        return IRQ_NOT_FOUND;
    }

    *irqp = id;
    return IRQ_FOUND;
}

void gic_eoi(irq_no irq)
{
    __asm__ volatile("msr ICC_EOIR1_EL1, %0" ::"r"((uint64_t)(uint32_t)irq) : "memory");
    __asm__ volatile("isb" ::: "memory");
}

void gic_disable_int(irq_no irq)
{
    if (irq < 0)
    {
        return;
    }

    if (irq < 32)
    {
        gic_v3_configure_ppi(irq, 0U, 0U);
        return;
    }

    uintptr_t gicd = (uintptr_t)GICV3_GICD_BASE;
    uint32_t index = (uint32_t)irq / 32U;
    uint32_t bit = (uint32_t)irq % 32U;
    gic_mmio_write32(gicd + GICV3_GICD_ICENABLER_OFFSET + (index * 4U), 1U << bit);
    __asm__ volatile("dsb sy" ::: "memory");
}

void gic_enable_int(irq_no irq)
{
    if (irq < 0)
    {
        return;
    }

    if (irq < 32)
    {
        gic_v3_configure_ppi(irq, 1U, 0U);
        return;
    }

    uintptr_t gicd = (uintptr_t)GICV3_GICD_BASE;
    uint32_t index = (uint32_t)irq / 32U;
    uint32_t bit = (uint32_t)irq % 32U;
    gic_mmio_write32(gicd + GICV3_GICD_ISENABLER_OFFSET + (index * 4U), 1U << bit);
    __asm__ volatile("dsb sy" ::: "memory");
}

void gic_clear_pending(irq_no irq)
{
    if (irq < 0)
    {
        return;
    }

    if (irq < 32)
    {
        gic_v3_configure_ppi(irq, 0U, 1U);
        return;
    }

    uintptr_t gicd = (uintptr_t)GICV3_GICD_BASE;
    uint32_t index = (uint32_t)irq / 32U;
    uint32_t bit = (uint32_t)irq % 32U;
    gic_mmio_write32(gicd + GICV3_GICD_ICPENDR_OFFSET + (index * 4U), 1U << bit);
    __asm__ volatile("dsb sy" ::: "memory");
}

void gic_set_priority_mask(uint32_t mask)
{
    __asm__ volatile("msr ICC_PMR_EL1, %0" ::"r"((uint64_t)(mask & 0xFFU)) : "memory");
    __asm__ volatile("isb" ::: "memory");
}

uint32_t gic_get_priority_mask(void)
{
    uint64_t pmr;
    __asm__ volatile("mrs %0, ICC_PMR_EL1" : "=r"(pmr));
    return (uint32_t)(pmr & 0xFFU);
}
