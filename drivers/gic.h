/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#ifndef GIC_H
#define GIC_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#if !defined(_BOARD_H)
#include "board.h"
#endif /* !_BOARD_H */

#include <stdint.h>
#include "exception.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * MACROS
 * ========================================================================== */
/* Select GICv2 or GICv3 at build time (default: GICv2). */
#ifndef GIC_VERSION
#define GIC_VERSION 2
#endif

#if (GIC_VERSION != 2) && (GIC_VERSION != 3)
#error "GIC_VERSION must be 2 or 3"
#endif

/* ==========================================================================
 * TYPES
 * ========================================================================== */
typedef int32_t irq_no; /* IRQ number */

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Initialize the configured GIC (GICv2 or GICv3).
 *
 * Configures the distributor/redistributor and CPU interface, enables the
 * timer PPI, and leaves the GIC ready to deliver IRQs.
 */
void gic_initialize(void);

/**
 * @brief Acknowledge the next pending interrupt through the CPU interface.
 * @param[out] irqp Receives the acknowledged interrupt ID on success.
 * @return IRQ_FOUND if an interrupt was acknowledged, IRQ_NOT_FOUND if spurious.
 */
int gic_find_pending_irq(irq_no *irqp);

/**
 * @brief Signal end of interrupt to the GIC CPU interface.
 * @param irq Interrupt ID acknowledged for the current interrupt.
 */
void gic_eoi(irq_no irq);

/**
 * @brief Disable an interrupt in the GIC distributor/redistributor.
 * @param irq Interrupt ID to disable.
 */
void gic_disable_int(irq_no irq);

/**
 * @brief Enable an interrupt in the GIC distributor/redistributor.
 * @param irq Interrupt ID to enable.
 */
void gic_enable_int(irq_no irq);

/**
 * @brief Clear a pending interrupt in the GIC distributor/redistributor.
 * @param irq Interrupt ID whose pending bit is cleared.
 */
void gic_clear_pending(irq_no irq);

/**
 * @brief Set the CPU interface interrupt priority mask.
 * @param mask Priority mask value; interrupts with priority number >= mask
 *        are masked (subject to GIC implementation rules).
 */
void gic_set_priority_mask(uint32_t mask);

/**
 * @brief Read the CPU interface interrupt priority mask.
 * @return Current priority mask value.
 */
uint32_t gic_get_priority_mask(void);

#ifdef __cplusplus
}
#endif

#endif /* GIC_H */
