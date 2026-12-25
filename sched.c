#include "sched.h"
#include <stddef.h>
#include <stdbool.h>
#include "task.h"
#include "printf.h"
#include "timer.h"

/* Set to 1 to pend a context switch from an ISR. */
volatile uint64_t ullPortYieldRequired = 0;

typedef struct TCBQueue_s
{
    struct TCB_s *pHead;
} TCBQueue_t;

struct TCB_s *g_pRunningTask = NULL;
TCBQueue_t g_readyQueue;
TCBQueue_t g_blockedQueue;

static bool g_schedulerStarted = false;

/**
 * @brief Remove a task from a scheduler queue.
 * @param pQueue Queue to remove the task from.
 * @param pTask Task to remove.
 */
static void SchedRemoveFromQueue(TCBQueue_t *pQueue, struct TCB_s *pTask);

/**
 * @brief Insert a task into a scheduler queue sorted by descending priority.
 * @param pQueue Queue to insert into.
 * @param pTask Task to insert.
 */
static void SchedAddToQueue(TCBQueue_t *pQueue, struct TCB_s *pTask);

/**
 * @brief Remove and return the highest-priority task from a queue.
 * @param pQueue Queue to pop from.
 * @return Removed task, or NULL if the queue is empty.
 */
static struct TCB_s *SchedPopHead(TCBQueue_t *pQueue);

#define IDLE_STACK_DEPTH 0x200u

static StackType_t idleTaskStack[IDLE_STACK_DEPTH];
static void SchedIdleTask(void)
{
    while (1)
    {
        /* Idle waits for the next interrupt instead of busy-spinning. */
        __asm__ volatile("wfi" ::: "memory");
    }
}

void SchedulerInit(void)
{
    g_pRunningTask = NULL;
    g_readyQueue.pHead = NULL;
    g_blockedQueue.pHead = NULL;
    g_schedulerStarted = false;
    ullPortYieldRequired = 0;

    TaskCreate("IdleTask", 0, SchedIdleTask, idleTaskStack, IDLE_STACK_DEPTH);
}

static void SchedAddToQueue(TCBQueue_t *pQueue, struct TCB_s *pTask)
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

    struct TCB_s *pPrevTask = NULL;
    for (struct TCB_s *pT = pQueue->pHead; pT != NULL; pT = pT->pNext)
    {
        /* Higher numeric priority runs first; equal priorities are FIFO. */
        if (pTask->priority > pT->priority)
        {
            pTask->pNext = pT;
            if (pPrevTask == NULL)
            {
                pQueue->pHead = pTask;
            }
            else
            {
                pPrevTask->pNext = pTask;
            }
            return;
        }
        pPrevTask = pT;
    }

    pPrevTask->pNext = pTask;
}

static void SchedRemoveFromQueue(TCBQueue_t *pQueue, struct TCB_s *pTask)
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

static struct TCB_s *SchedPopHead(TCBQueue_t *pQueue)
{
    struct TCB_s *pRetVal = pQueue->pHead;
    if (pRetVal != NULL)
    {
        pQueue->pHead = pRetVal->pNext;
        pRetVal->pNext = NULL;
    }
    return pRetVal;
}

void SchedulerAddTask(struct TCB_s *pTask)
{
    if (pTask == NULL)
    {
        return;
    }

    pTask->pNext = NULL;
    pTask->blocked = false;
    SchedAddToQueue(&g_readyQueue, pTask);

    /* If the scheduler is already running, a new higher-priority task
     * should preempt the current one at the next opportunity. */
    if (g_schedulerStarted && g_pRunningTask != NULL && pTask->priority > g_pRunningTask->priority)
    {
        RescheduleRequest();
    }
}

void SchedulerStart(void)
{
    g_pRunningTask = SchedPopHead(&g_readyQueue);
    if (g_pRunningTask == NULL)
    {
        while (1)
        {
            /* No runnable task: wait for an interrupt (should not happen). */
            __asm__ volatile("wfi" ::: "memory");
        }
    }

    g_schedulerStarted = true;
    StartFirstTask();
}

void RescheduleRequest(void)
{
    ullPortYieldRequired = 1;
}

void SchedYield(void)
{
    /*
     * SVC #0 is a synchronous exception handled by SWIInterruptHandler
     * (ESR_EL1.EC == 0x15).  The memory clobber ensures task/queue state
     * updates are visible to the scheduler code that runs in the handler.
     */
    __asm__ volatile("svc #0" ::: "memory");
}

/* Move any blocked tasks whose wake-up time has elapsed to the ready queue.
 * Returns the number of tasks moved. */
int SchedCheckBlockedTasks(void)
{
    int moved = 0;
    uint64_t now = GetTimeMS();
    struct TCB_s *pT = g_blockedQueue.pHead;

    while (pT != NULL)
    {
        struct TCB_s *pNext = pT->pNext;

        if (now >= pT->wakeTimeMS)
        {
            SchedRemoveFromQueue(&g_blockedQueue, pT);
            pT->blocked = false;
            pT->wakeTimeMS = 0;
            SchedAddToQueue(&g_readyQueue, pT);
            moved++;
        }

        pT = pNext;
    }

    return moved;
}

void RescheduleNow(void)
{
    uint64_t now = GetTimeMS();

    SchedCheckBlockedTasks();

    struct TCB_s *pPreviousRunningTask = g_pRunningTask;

    if (pPreviousRunningTask == NULL)
    {
        g_pRunningTask = SchedPopHead(&g_readyQueue);
        return;
    }

    if (pPreviousRunningTask->blocked && pPreviousRunningTask->wakeTimeMS > now)
    {
        SchedAddToQueue(&g_blockedQueue, pPreviousRunningTask);
    }
    else
    {
        pPreviousRunningTask->blocked = false;
        SchedAddToQueue(&g_readyQueue, pPreviousRunningTask);
    }

    struct TCB_s *pNextRunningTask = SchedPopHead(&g_readyQueue);
    if (pNextRunningTask == NULL)
    {
        /* Should not happen because the idle task is always runnable, but
         * recover rather than leaving g_pRunningTask dangling. */
        if (pPreviousRunningTask->blocked)
        {
            SchedRemoveFromQueue(&g_blockedQueue, pPreviousRunningTask);
            pPreviousRunningTask->blocked = false;
        }
        return;
    }

    g_pRunningTask = pNextRunningTask;
}

void SchedShow(void)
{
    printf("------------------------------------------------------------\r\n");
    if (g_pRunningTask != NULL)
    {
        printf("Running task: \"%s\"\r\n", g_pRunningTask->pcTaskName);
    }
    else
    {
        printf("Running task: (scheduler not started)\r\n");
    }
    printf("Ready tasks: ");
    for (struct TCB_s *pT = g_readyQueue.pHead; pT != NULL; pT = pT->pNext)
    {
        printf("\"%s\", ", pT->pcTaskName);
    }
    printf("\r\n");
    printf("Blocked tasks: ");
    for (struct TCB_s *pT = g_blockedQueue.pHead; pT != NULL; pT = pT->pNext)
    {
        printf("\"%s\", ", pT->pcTaskName);
    }
    printf("\r\n");
    printf("------------------------------------------------------------\r\n");
}

void SchedSleepUntil(uint64_t wakeTimeMS)
{
    if (g_pRunningTask == NULL)
    {
        return;
    }

    if (wakeTimeMS <= GetTimeMS())
    {
        return;
    }

    g_pRunningTask->wakeTimeMS = wakeTimeMS;
    g_pRunningTask->blocked = true;
    SchedYield();
}
