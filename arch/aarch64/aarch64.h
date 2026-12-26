/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#if !defined(_AARCH64_H)
#define _AARCH64_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * MACROS
 * ========================================================================== */
/* Timer */
#define CNTV_CTL_ENABLE (1 << 0)  /* Enables the timer */
#define CNTV_CTL_IMASK (1 << 1)   /* Timer interrupt mask bit */
#define CNTV_CTL_ISTATUS (1 << 2) /* The status of the timer interrupt. This bit is read-only */

/*
 * Wait For Interrupt: suspend execution until an interrupt or debug event
 * becomes pending.  The "memory" clobber prevents compiler reordering across
 * the wait point.
 */
#define wfi() asm volatile("wfi" : : : "memory")

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Read the virtual timer control register (CNTV_CTL_EL0).
 * @return Current CNTV_CTL_EL0 value.
 */
uint32_t aarch64_get_cntv_ctl(void);

/**
 * @brief Disable the AArch64 virtual timer (CNTV).
 */
void aarch64_disable_cntv(void);

/**
 * @brief Enable the AArch64 virtual timer (CNTV).
 */
void aarch64_enable_cntv(void);

/**
 * @brief Read the system counter frequency register (CNTFRQ_EL0).
 * @return Counter frequency in Hz.
 */
uint32_t aarch64_get_cntfrq_el0(void);

/**
 * @brief Write the system counter frequency register (CNTFRQ_EL0).
 * @param cntfrq_el0 Counter frequency in Hz.
 */
void aarch64_set_cntfrq_el0(uint32_t cntfrq_el0);

/**
 * @brief Read the virtual counter value register (CNTVCT_EL0).
 * @return Current 64-bit virtual counter value.
 */
uint64_t aarch64_get_cntvct_el0(void);

/**
 * @brief Read the virtual timer compare value register (CNTV_CVAL_EL0).
 * @return Current 64-bit compare value.
 */
uint64_t aarch64_get_cntv_cval_el0(void);

/**
 * @brief Write the virtual timer compare value register (CNTV_CVAL_EL0).
 * @param cntv_cval_el0 Compare value at which the timer fires.
 */
void aarch64_set_cntv_cval_el0(uint64_t cntv_cval_el0);

/**
 * @brief Read the exception syndrome register (ESR_EL1).
 */
uint64_t aarch64_get_esr_el1(void);

/**
 * @brief Read the exception link register (ELR_EL1).
 */
uint64_t aarch64_get_elr_el1(void);

/**
 * @brief Read the fault address register (FAR_EL1).
 */
uint64_t aarch64_get_far_el1(void);

/**
 * @brief Read the saved program status register (SPSR_EL1).
 */
uint64_t aarch64_get_spsr_el1(void);

#ifdef __cplusplus
}
#endif

#endif /*  _AARCH64_H   */
