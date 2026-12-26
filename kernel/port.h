/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#ifndef PORT_H
#define PORT_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * VARIABLES
 * ========================================================================== */
/*
 * Symbols shared with portASM.S and the exception assembly paths.
 * These must retain external linkage.
 */
extern volatile uint64_t ullPortYieldRequired;     /**< Pending context-switch flag. */
extern volatile uint64_t ullPortInterruptNesting;  /**< Current IRQ nesting depth. */
extern volatile uint64_t ullCriticalNesting;       /**< Per-task critical nesting count. */
extern volatile uint64_t ullPortTaskHasFPUContext; /**< Non-zero if current task uses FPU. */

struct TCB_s;
extern struct TCB_s *g_pRunningTask; /**< Currently running task control block. */

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Restore the context of the selected task and enter it.
 *
 * Implemented in portASM.S. This function does not return.
 */
void port_start_first_task(void) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif /* PORT_H */
