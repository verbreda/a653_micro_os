/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#ifndef GIC_V3_H
#define GIC_V3_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "gic.h"

#if GIC_VERSION != 3
#error "gic_v3.h included, but GIC_VERSION is not 3"
#endif

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * MACROS
 * ========================================================================== */
/* GICv3 MMIO bases for QEMU virt: GICD at 0x08000000, GICR at 0x080A0000. */
#define GICV3_GICD_BASE (GIC_BASE)
#define GICV3_GICR_BASE (GIC_BASE + 0x000A0000UL)
#define GICV3_GICR_STRIDE 0x00020000UL
#define GICV3_GICR_SGI_OFFSET 0x00010000UL

/* Distributor (GICD) register offsets. */
#define GICV3_GICD_CTLR_OFFSET 0x0000U
#define GICV3_GICD_TYPER_OFFSET 0x0004U
#define GICV3_GICD_IGROUPR_OFFSET 0x0080U
#define GICV3_GICD_ISENABLER_OFFSET 0x0100U
#define GICV3_GICD_ICENABLER_OFFSET 0x0180U
#define GICV3_GICD_ICPENDR_OFFSET 0x0280U
#define GICV3_GICD_IPRIORITYR_OFFSET 0x0400U

/* Redistributor (GICR) register offsets. */
#define GICV3_GICR_WAKER_OFFSET 0x0014U

/* Redistributor SGI/PPI frame (GICR SGI_base) register offsets. */
#define GICV3_GICR_IGROUPR0_OFFSET 0x0080U
#define GICV3_GICR_ISENABLER0_OFFSET 0x0100U
#define GICV3_GICR_ICENABLER0_OFFSET 0x0180U
#define GICV3_GICR_ICPENDR0_OFFSET 0x0280U
#define GICV3_GICR_IPRIORITYR0_OFFSET 0x0400U
#define GICV3_GICR_ICFGR0_OFFSET 0x0C00U
#define GICV3_GICR_ICFGR1_OFFSET 0x0C04U

/* Distributor control bits. */
#define GICV3_GICD_CTLR_ENABLE_GRP0 (1U << 0)
#define GICV3_GICD_CTLR_ENABLE_GRP1NS (1U << 1)
#define GICV3_GICD_CTLR_ENABLE_GRP1S (1U << 2)
#define GICV3_GICD_CTLR_ARE_NS (1U << 4)
#define GICV3_GICD_CTLR_ARE_S (1U << 5)
#define GICV3_GICD_CTLR_RWP (1U << 31)

/* Redistributor waker bits. */
#define GICV3_GICR_WAKER_PROCESSOR_SLEEP (1U << 1)
#define GICV3_GICR_WAKER_CHILDREN_ASLEEP (1U << 2)

/* GICv3 CPU-interface constants. */
#define GICV3_IAR_INTID_MASK 0x00FFFFFFU
#define GICV3_SPURIOUS_INTID 1023U
#define GICV3_TIMER_PRIORITY 0xF0U
#define GICV3_PMR_PRIO_MIN 0xFFU
#define GICV3_CPU_INDEX 0U

#ifdef __cplusplus
}
#endif

#endif /* GIC_V3_H */
