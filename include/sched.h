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
int SchedulerInit(void);

/**
 * @brief Check whether the scheduler has been initialized.
 */
bool SchedulerIsInitialized(void);

/**
 * @brief Return the current running task name, or "(none)" before start.
 */
const char *SchedulerCurrentTaskName(void);

/**
 * @brief Select the highest-priority ready task and start the scheduler.
 *
 * Does not return.
 */
void SchedulerStart(void) __attribute__((noreturn));

/**
 * @brief Request a context switch at the next scheduling point.
 */
void RescheduleRequest(void);

/**
 * @brief Re-evaluate the ready/blocked queues and select the next task to run.
 *
 * Must be called with interrupts masked, normally from the SWI or IRQ
 * context-switch path.
 */
void RescheduleNow(void);

/**
 * @brief Voluntarily yield the CPU via an SVC exception.
 */
void SchedYield(void);

/**
 * @brief Move blocked tasks whose wake-up time has elapsed to the ready queue.
 * @return Number of tasks moved from the blocked queue to the ready queue.
 */
int SchedCheckBlockedTasks(void);

/**
 * @brief Print the current scheduler state (running, ready, and blocked tasks).
 */
void SchedShow(void);

/**
 * @brief Block the current task until an absolute time in ticks.
 * @param wakeTimeTicks Absolute time, from GetTicks(), at which to wake.
 */
void SchedSleepUntilTicks(uint64_t wakeTimeTicks);

/**
 * @brief Block the current task until an absolute time in milliseconds.
 * @param wakeTimeMS Absolute time, from GetTimeMS(), at which to wake.
 */
void SchedSleepUntil(uint64_t wakeTimeMS);

/**
 * @brief Save DAIF state and mask IRQs for scheduler-queue access.
 *
 * Internal scheduler lock used by task/scheduler APIs and ISR paths. Calls
 * may nest; each SchedLock() must be paired with SchedUnlock() using the
 * returned state.
 * @return Previous DAIF register value.
 */
uint64_t SchedLock(void);

/**
 * @brief Restore IRQ masking state saved by SchedLock().
 * @param state Value returned by the matching SchedLock() call.
 */
void SchedUnlock(uint64_t state);

#ifdef __cplusplus
}
#endif

#endif
