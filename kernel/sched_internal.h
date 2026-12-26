/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#ifndef SCHED_INTERNAL_H
#define SCHED_INTERNAL_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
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
 * @brief Add a task to the ready queue and check whether it should preempt.
 * @param pTask Task control block to make ready and enqueue.
 * @return true if the scheduler requested a reschedule, false otherwise.
 */
bool sched_add_task(struct TCB_s *pTask);

/**
 * @brief Reorder a ready task after its priority changes.
 * @param pTask Task whose priority was updated.
 * @return true if the new priority requires preempting the running task.
 */
bool sched_priority_changed(struct TCB_s *pTask);

/**
 * @brief Remove a task from the ready and blocked queues.
 * @param pTask Task control block to remove.
 */
void sched_remove_task(struct TCB_s *pTask);

/**
 * @brief Check whether a task handle refers to the idle task.
 * @param xTask Task handle to test.
 * @return true if xTask is the idle task, false otherwise.
 */
bool sched_is_idle_task(TaskHandle_t xTask);

#ifdef __cplusplus
}
#endif

#endif /* SCHED_INTERNAL_H */
