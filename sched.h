#ifndef SCHED_H
#define SCHED_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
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
 */
void SchedulerInit(void);

/**
 * @brief Restore the context of the selected task and start execution.
 *
 * Implemented in portASM.S; does not return.
 */
extern void StartFirstTask(void);

/**
 * @brief Select the highest-priority ready task and start the scheduler.
 *
 * Does not return.
 */
void SchedulerStart(void);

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
 * @brief Add a task to the ready queue.
 * @param pTask Task control block to add.
 */
void SchedulerAddTask(struct TCB_s *pTask);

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
