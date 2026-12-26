/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#ifndef SCHED_H
#define SCHED_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include <stdbool.h>
#include "task.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Initialize the scheduler data structures and create the idle task.
 * @return 0 on success, -1 if the scheduler is already initialized or the
 *         idle task could not be created.
 */
int sched_init(void);

/**
 * @brief Check whether the scheduler has been initialized.
 */
bool sched_is_initialized(void);

/**
 * @brief Return the current running task name, or "(none)" before start.
 */
const char *sched_current_task_name(void);

/**
 * @brief Select the highest-priority ready task and start the scheduler.
 *
 * Does not return.
 */
void sched_start(void) __attribute__((noreturn));

/**
 * @brief Request a context switch at the next scheduling point.
 */
void sched_reschedule_request(void);

/**
 * @brief Re-evaluate the ready/blocked queues and select the next task to run.
 *
 * Must be called with interrupts masked, normally from the SWI or IRQ
 * context-switch path.
 */
void sched_reschedule_now(void);

/**
 * @brief Voluntarily yield the CPU via an SVC exception.
 */
void sched_yield(void);

/**
 * @brief Move blocked tasks whose wake-up time has elapsed to the ready queue.
 * @return Number of tasks moved from the blocked queue to the ready queue.
 */
int sched_check_blocked_tasks(void);

/**
 * @brief Print the current scheduler state (running, ready, and blocked tasks).
 */
void sched_show(void);

/**
 * @brief Block the current task until an absolute time in ticks.
 * @param wakeTimeTicks Absolute time, from timer_get_ticks(), at which to wake.
 */
void sched_sleep_until_ticks(uint64_t wakeTimeTicks);

/**
 * @brief Block the current task until an absolute time in milliseconds.
 * @param wakeTimeMS Absolute time, from timer_get_time_ms(), at which to wake.
 */
void sched_sleep_until(uint64_t wakeTimeMS);

/**
 * @brief Save DAIF state and mask IRQs for scheduler-queue access.
 *
 * Internal scheduler lock used by task/scheduler APIs and ISR paths. Calls
 * may nest; each sched_lock() must be paired with sched_unlock() using the
 * returned state.
 * @return Previous DAIF register value.
 */
uint64_t sched_lock(void);

/**
 * @brief Restore IRQ masking state saved by sched_lock().
 * @param state Value returned by the matching sched_lock() call.
 */
void sched_unlock(uint64_t state);

#ifdef __cplusplus
}
#endif

#endif
