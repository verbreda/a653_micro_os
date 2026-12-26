#ifndef TASK_QUEUE_H
#define TASK_QUEUE_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "task.h"

/* ==========================================================================
 * TYPES
 * ========================================================================== */
/**
 * @brief Singly linked queue of task control blocks.
 */
typedef struct TCBQueue_s
{
    struct TCB_s *pHead; /**< Head of the queue, or NULL when empty. */
} TCBQueue_t;

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Initialize an empty task queue.
 * @param pQueue Queue to initialize.
 */
void TaskQueueInit(TCBQueue_t *pQueue);

/**
 * @brief Insert a task into a queue ordered by descending priority.
 *
 * Equal-priority tasks are kept in FIFO order. NULL arguments are ignored.
 * @param pQueue Queue to modify.
 * @param pTask Task to insert.
 */
void TaskQueueAdd(TCBQueue_t *pQueue, struct TCB_s *pTask);

/**
 * @brief Remove a task from a queue if present.
 * @param pQueue Queue to modify.
 * @param pTask Task to remove.
 */
void TaskQueueRemove(TCBQueue_t *pQueue, struct TCB_s *pTask);

/**
 * @brief Remove and return the highest-priority task from a queue.
 * @param pQueue Queue to pop from.
 * @return Removed task, or NULL if the queue is empty.
 */
struct TCB_s *TaskQueuePopHead(TCBQueue_t *pQueue);

#endif /* TASK_QUEUE_H */
