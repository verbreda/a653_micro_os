/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#if !defined(_BOARD_H)
#define _BOARD_H

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * MACROS
 * ========================================================================== */
/*
 * GIC on QEMU Virt
 */
#define QEMU_VIRT_GIC_BASE (0x08000000)
#define QEMU_VIRT_GIC_INT_MAX (64)
#define QEMU_VIRT_GIC_PRIO_MAX (16)
/* SGI: Interrupt IDs 0-15 */
/* PPI: Interrupt IDs 16-31 */
/* SPI: Interrupt IDs 32-63 */
#define QEMU_VIRT_GIC_INTNO_SGIO (0)
#define QEMU_VIRT_GIC_INTNO_PPIO (16)
#define QEMU_VIRT_GIC_INTNO_SPIO (32)

#define GIC_BASE (QEMU_VIRT_GIC_BASE)
#define GIC_INT_MAX (QEMU_VIRT_GIC_INT_MAX)
#define GIC_PRIO_MAX (QEMU_VIRT_GIC_PRIO_MAX)
#define GIC_INTNO_SGI0 (QEMU_VIRT_GIC_INTNO_SGIO)
#define GIC_INTNO_PPI0 (QEMU_VIRT_GIC_INTNO_PPIO)
#define GIC_INTNO_SPI0 (QEMU_VIRT_GIC_INTNO_SPIO)

#define GIC_PRI_SHIFT (4)
#define GIC_PRI_MASK (0x0f)

#define TIMER_IRQ (27) /** Timer IRQ  */

#define QEMU_VIRT_UART0_BASE (0x09000000UL)
#define QEMU_VIRT_UART0_DR (QEMU_VIRT_UART0_BASE + 0x000UL)
#define QEMU_VIRT_UART0_FR (QEMU_VIRT_UART0_BASE + 0x018UL)

#ifdef __cplusplus
}
#endif

#endif /* _BOARD_H */
