/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include "aarch64.h"

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */

/* CNTV_CTL_EL0, Counter-timer Virtual Timer Control register
    Control register for the virtual timer.

    ISTATUS, bit [2]:    The status of the timer interrupt.
    IMASK, bit [1]:        Timer interrupt mask bit.
    ENABLE, bit [0]:    Enables the timer.
*/
uint32_t aarch64_get_cntv_ctl(void)
{
    uint32_t cntv_ctl;

    __asm__ __volatile__("mrs %0, CNTV_CTL_EL0\n\t" : "=r"(cntv_ctl) : : "memory");
    return cntv_ctl;
}

void aarch64_disable_cntv(void)
{
    uint32_t cntv_ctl;

    cntv_ctl = aarch64_get_cntv_ctl();
    cntv_ctl &= ~CNTV_CTL_ENABLE;
    __asm__ __volatile__("msr CNTV_CTL_EL0, %0\n\t" : : "r"(cntv_ctl) : "memory");
}

void aarch64_enable_cntv(void)
{
    uint32_t cntv_ctl;

    cntv_ctl = aarch64_get_cntv_ctl();
    cntv_ctl |= CNTV_CTL_ENABLE;
    __asm__ __volatile__("msr CNTV_CTL_EL0, %0\n\t" : : "r"(cntv_ctl) : "memory");
}

/*
CNTFRQ_EL0, Counter-timer Frequency register
    Holds the clock frequency of the system counter.
*/
uint32_t aarch64_get_cntfrq_el0(void)
{
    uint32_t cntfrq_el0;

    __asm__ __volatile__("mrs %0, CNTFRQ_EL0\n\t" : "=r"(cntfrq_el0) : : "memory");
    return cntfrq_el0;
}

void aarch64_set_cntfrq_el0(uint32_t cntfrq_el0)
{
    __asm__ __volatile__("msr CNTFRQ_EL0, %0\n\t" : : "r"(cntfrq_el0) : "memory");
}

/* CNTVCT_EL0, Counter-timer Virtual Count register
    Holds the 64-bit virtual count value.
*/
uint64_t aarch64_get_cntvct_el0(void)
{
    uint64_t cntvct_el0;

    __asm__ __volatile__("mrs %0, CNTVCT_EL0\n\t" : "=r"(cntvct_el0) : : "memory");
    return cntvct_el0;
}

/* CNTV_CVAL_EL0, Counter-timer Virtual Timer CompareValue register
    Holds the compare value for the virtual timer.
*/
uint64_t aarch64_get_cntv_cval_el0(void)
{
    uint64_t cntv_cval_el0;

    __asm__ __volatile__("mrs %0, CNTV_CVAL_EL0\n\t" : "=r"(cntv_cval_el0) : : "memory");
    return cntv_cval_el0;
}

void aarch64_set_cntv_cval_el0(uint64_t cntv_cval_el0)
{
    __asm__ __volatile__("msr CNTV_CVAL_EL0, %0\n\t" : : "r"(cntv_cval_el0) : "memory");
}

uint64_t aarch64_get_esr_el1(void)
{
    uint64_t esr_el1;

    __asm__ __volatile__("mrs %0, ESR_EL1\n\t" : "=r"(esr_el1) : : "memory");
    return esr_el1;
}

uint64_t aarch64_get_elr_el1(void)
{
    uint64_t elr_el1;

    __asm__ __volatile__("mrs %0, ELR_EL1\n\t" : "=r"(elr_el1) : : "memory");
    return elr_el1;
}

uint64_t aarch64_get_far_el1(void)
{
    uint64_t far_el1;

    __asm__ __volatile__("mrs %0, FAR_EL1\n\t" : "=r"(far_el1) : : "memory");
    return far_el1;
}

uint64_t aarch64_get_spsr_el1(void)
{
    uint64_t spsr_el1;

    __asm__ __volatile__("mrs %0, SPSR_EL1\n\t" : "=r"(spsr_el1) : : "memory");
    return spsr_el1;
}
