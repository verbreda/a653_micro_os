/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "task_queue.h"
#include <stddef.h>

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
void task_queue_init(TCBQueue_t *pQueue)
{
    if (pQueue != NULL)
    {
        pQueue->pHead = NULL;
    }
}

void task_queue_add(TCBQueue_t *pQueue, struct TCB_s *pTask)
{
    if (pQueue == NULL || pTask == NULL)
    {
        return;
    }

    pTask->pNext = NULL;

    if (pQueue->pHead == NULL)
    {
        pQueue->pHead = pTask;
        return;
    }

    if (pTask->priority > pQueue->pHead->priority)
    {
        pTask->pNext = pQueue->pHead;
        pQueue->pHead = pTask;
        return;
    }

    struct TCB_s *pPrevTask = pQueue->pHead;
    for (struct TCB_s *pT = pPrevTask->pNext; pT != NULL; pT = pT->pNext)
    {
        /* Higher numeric priority runs first; equal priorities are FIFO. */
        if (pTask->priority > pT->priority)
        {
            pTask->pNext = pT;
            pPrevTask->pNext = pTask;
            return;
        }
        pPrevTask = pT;
    }

    pPrevTask->pNext = pTask;
}

void task_queue_remove(TCBQueue_t *pQueue, struct TCB_s *pTask)
{
    if (pQueue == NULL || pTask == NULL)
    {
        return;
    }

    struct TCB_s *pPrevTask = NULL;
    for (struct TCB_s *pT = pQueue->pHead; pT != NULL; pT = pT->pNext)
    {
        if (pT == pTask)
        {
            if (pPrevTask == NULL)
            {
                pQueue->pHead = pT->pNext;
            }
            else
            {
                pPrevTask->pNext = pT->pNext;
            }
            pTask->pNext = NULL;
            return;
        }
        pPrevTask = pT;
    }
}

struct TCB_s *task_queue_pop_head(TCBQueue_t *pQueue)
{
    if (pQueue == NULL)
    {
        return NULL;
    }

    struct TCB_s *pRetVal = pQueue->pHead;
    if (pRetVal != NULL)
    {
        pQueue->pHead = pRetVal->pNext;
        pRetVal->pNext = NULL;
    }
    return pRetVal;
}
