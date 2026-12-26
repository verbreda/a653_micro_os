/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#ifndef CONFIG_H
#define CONFIG_H

/* ==========================================================================
 * MACROS
 * ========================================================================== */
/* Maximum number of tasks including the idle task. */
#define CONFIG_MAX_TASKS 16

/* Maximum task name length including the terminating null character. */
#define CONFIG_MAX_TASK_NAME_LEN 32

/* Scheduler tick rate in Hz. */
#define CONFIG_TICK_RATE_HZ 1000

/* Minimum task stack depth in StackType_t words (2 KiB). */
#define CONFIG_MIN_STACK_WORDS 256u

/* Stack depth reserved for the idle task in StackType_t words. */
#define CONFIG_IDLE_STACK_WORDS 0x200u

/* Default application task stack depth in StackType_t words. */
#define CONFIG_DEFAULT_TASK_STACK_WORDS 0x500u

/* Timer ticks between time-slice reschedule requests. */
#define CONFIG_TIME_SLICE_TICKS 100u

/* Enable runtime assertions and API lifecycle checks. */
#ifndef CONFIG_ENABLE_ASSERTIONS
#define CONFIG_ENABLE_ASSERTIONS 1
#endif

#endif /* CONFIG_H */
