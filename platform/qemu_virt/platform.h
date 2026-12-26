/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#ifndef PLATFORM_H
#define PLATFORM_H

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Initialize board-specific hardware required before kernel startup.
 *
 * Configures the interrupt controller and platform devices. Must be called
 * before sched_init() and timer_start().
 */
void platform_init(void);

#ifdef __cplusplus
}
#endif

#endif /* PLATFORM_H */
