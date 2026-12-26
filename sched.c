/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "sched.h"
#include <stddef.h>
#include <stdbool.h>
#include "task.h"
#include "printf.h"
#include "timer.h"
#include "uart.h"

/* ==========================================================================
 * MACROS
 * ========================================================================== */
#define IDLE_STACK_DEPTH 0x200u

/* ==========================================================================
 * TYPES
 * ========================================================================== */
typedef struct TCBQueue_s
{
    struct TCB_s *pHead;
} TCBQueue_t;

/* ==========================================================================
 * VARIABLES
 * ========================================================================== */
/* Set to 1 to pend a context switch from an ISR. */
volatile uint64_t ullPortYieldRequired = 0;

extern volatile uint64_t ullPortInterruptNesting;

struct TCB_s *g_pRunningTask = NULL;
static TCBQueue_t g_readyQueue;
static TCBQueue_t g_blockedQueue;

static bool g_schedulerStarted = false;
static TaskHandle_t g_idleTask = NULL;

static StackType_t idleTaskStack[IDLE_STACK_DEPTH];

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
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

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
static void SchedIdleTask(void *pvParameters)
{
    (void)pvParameters;

    while (1)
    {
        /* Idle waits for the next interrupt instead of busy-spinning. */
        __asm__ volatile("wfi" ::: "memory");
    }
}

uint64_t SchedLock(void)
{
    uint64_t daif;
    __asm__ volatile("mrs %0, daif" : "=r"(daif)::"memory");
    DISABLE_INTERRUPTS();
    return daif;
}

void SchedUnlock(uint64_t state)
{
    if ((state & (1ULL << 7)) == 0ULL)
    {
        ENABLE_INTERRUPTS();
    }
}

void SchedulerInit(void)
{
    uint64_t lockState = SchedLock();

    g_pRunningTask = NULL;
    g_readyQueue.pHead = NULL;
    g_blockedQueue.pHead = NULL;
    g_schedulerStarted = false;
    g_idleTask = NULL;
    ullPortYieldRequired = 0;

    g_idleTask = TaskCreate("IdleTask", 0, SchedIdleTask, NULL, idleTaskStack, IDLE_STACK_DEPTH);

    SchedUnlock(lockState);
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

static void SchedRemoveFromQueues(struct TCB_s *pTask)
{
    SchedRemoveFromQueue(&g_readyQueue, pTask);
    SchedRemoveFromQueue(&g_blockedQueue, pTask);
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

    uint64_t lockState = SchedLock();

    pTask->pNext = NULL;
    pTask->state = TASK_STATE_READY;
    SchedAddToQueue(&g_readyQueue, pTask);

    /* If the scheduler is already running, a new higher-priority task
     * should preempt the current one at the next opportunity. */
    if (g_schedulerStarted && g_pRunningTask != NULL && pTask->priority > g_pRunningTask->priority)
    {
        RescheduleRequest();
    }

    SchedUnlock(lockState);
}

void SchedulerStart(void)
{
    uint64_t lockState = SchedLock();

    g_pRunningTask = SchedPopHead(&g_readyQueue);
    if (g_pRunningTask != NULL)
    {
        g_pRunningTask->state = TASK_STATE_RUNNING;
        g_schedulerStarted = true;
    }

    SchedUnlock(lockState);

    if (g_pRunningTask == NULL)
    {
        while (1)
        {
            /* No runnable task: wait for an interrupt (should not happen). */
            __asm__ volatile("wfi" ::: "memory");
        }
    }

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
    uint64_t lockState = SchedLock();
    int moved = 0;
    uint64_t now = GetTimeMS();
    struct TCB_s *pT = g_blockedQueue.pHead;

    while (pT != NULL)
    {
        struct TCB_s *pNext = pT->pNext;

        if (now >= pT->wakeTimeMS)
        {
            SchedRemoveFromQueue(&g_blockedQueue, pT);
            pT->state = TASK_STATE_READY;
            pT->wakeTimeMS = 0;
            SchedAddToQueue(&g_readyQueue, pT);
            moved++;
        }

        pT = pNext;
    }

    SchedUnlock(lockState);
    return moved;
}

void RescheduleNow(void)
{
    uint64_t lockState = SchedLock();
    uint64_t now = GetTimeMS();

    SchedCheckBlockedTasks();

    struct TCB_s *pPreviousRunningTask = g_pRunningTask;

    if (pPreviousRunningTask == NULL)
    {
        g_pRunningTask = SchedPopHead(&g_readyQueue);
        if (g_pRunningTask != NULL)
        {
            g_pRunningTask->state = TASK_STATE_RUNNING;
        }
        SchedUnlock(lockState);
        return;
    }

    if (pPreviousRunningTask->state == TASK_STATE_RUNNING)
    {
        TaskCheckStackOverflow(pPreviousRunningTask);
        pPreviousRunningTask->state = TASK_STATE_READY;
        SchedAddToQueue(&g_readyQueue, pPreviousRunningTask);
    }
    else if (pPreviousRunningTask->state == TASK_STATE_BLOCKED)
    {
        TaskCheckStackOverflow(pPreviousRunningTask);
        if (pPreviousRunningTask->wakeTimeMS > now)
        {
            SchedAddToQueue(&g_blockedQueue, pPreviousRunningTask);
        }
        else
        {
            pPreviousRunningTask->state = TASK_STATE_READY;
            pPreviousRunningTask->wakeTimeMS = 0;
            SchedAddToQueue(&g_readyQueue, pPreviousRunningTask);
        }
    }
    /* Deleted or suspended current tasks are not re-queued. */

    struct TCB_s *pNextRunningTask = SchedPopHead(&g_readyQueue);
    if (pNextRunningTask == NULL)
    {
        /* Should not happen because the idle task is always runnable, but
         * keep the previous task running rather than leaving a dangling
         * pointer if it was requeued. */
        if (pPreviousRunningTask->state == TASK_STATE_READY)
        {
            SchedRemoveFromQueue(&g_readyQueue, pPreviousRunningTask);
            pPreviousRunningTask->state = TASK_STATE_RUNNING;
        }
        SchedUnlock(lockState);
        return;
    }

    TaskCheckStackOverflow(pNextRunningTask);
    pNextRunningTask->state = TASK_STATE_RUNNING;
    g_pRunningTask = pNextRunningTask;

    SchedUnlock(lockState);
}

void TaskDelete(TaskHandle_t xTask)
{
    TaskHandle_t target = (xTask != NULL) ? xTask : g_pRunningTask;
    if (target == NULL)
    {
        return;
    }

    uint64_t lockState = SchedLock();

    if (target->state == TASK_STATE_UNUSED || target == g_idleTask)
    {
        SchedUnlock(lockState);
        return;
    }

    bool self = (target == g_pRunningTask);

    if (self)
    {
        target->state = TASK_STATE_UNUSED;
        target->wakeTimeMS = 0;
        SchedUnlock(lockState);

        SchedYield();

        /* A deleted task must never be resumed. */
        for (;;)
        {
            __asm__ volatile("wfi" ::: "memory");
        }
    }

    SchedRemoveFromQueues(target);
    target->state = TASK_STATE_UNUSED;
    target->wakeTimeMS = 0;
    target->pxTopOfStack = NULL;

    SchedUnlock(lockState);
}

void TaskDeleteSelf(void)
{
    TaskDelete(NULL);
}

void TaskSuspend(TaskHandle_t xTask)
{
    TaskHandle_t target = (xTask != NULL) ? xTask : g_pRunningTask;
    if (target == NULL)
    {
        return;
    }

    uint64_t lockState = SchedLock();

    if (target->state == TASK_STATE_UNUSED || target->state == TASK_STATE_SUSPENDED ||
        target == g_idleTask)
    {
        SchedUnlock(lockState);
        return;
    }

    bool self = (target == g_pRunningTask);

    if (self)
    {
        target->state = TASK_STATE_SUSPENDED;
        target->wakeTimeMS = 0;
        SchedUnlock(lockState);

        SchedYield();
        return;
    }

    SchedRemoveFromQueues(target);
    target->state = TASK_STATE_SUSPENDED;
    target->wakeTimeMS = 0;

    SchedUnlock(lockState);
}

void TaskResume(TaskHandle_t xTask)
{
    if (xTask == NULL)
    {
        return;
    }

    bool needYield = false;
    uint64_t lockState = SchedLock();

    if (xTask->state == TASK_STATE_SUSPENDED)
    {
        xTask->wakeTimeMS = 0;
        xTask->state = TASK_STATE_READY;
        SchedAddToQueue(&g_readyQueue, xTask);

        if (g_schedulerStarted && g_pRunningTask != NULL &&
            g_pRunningTask->state == TASK_STATE_RUNNING &&
            xTask->priority > g_pRunningTask->priority)
        {
            RescheduleRequest();
            needYield = true;
        }
    }

    SchedUnlock(lockState);

    if (needYield && ullPortInterruptNesting == 0)
    {
        SchedYield();
    }
}

void TaskSetPriority(TaskHandle_t xTask, uint32_t prio)
{
    TaskHandle_t target = (xTask != NULL) ? xTask : g_pRunningTask;
    if (target == NULL)
    {
        return;
    }

    bool needYield = false;
    uint64_t lockState = SchedLock();

    if (target->state != TASK_STATE_UNUSED)
    {
        target->priority = prio;

        if (target->state == TASK_STATE_READY)
        {
            SchedRemoveFromQueue(&g_readyQueue, target);
            SchedAddToQueue(&g_readyQueue, target);
        }

        if (g_schedulerStarted && g_pRunningTask != NULL &&
            g_pRunningTask->state == TASK_STATE_RUNNING && g_readyQueue.pHead != NULL &&
            g_readyQueue.pHead->priority > g_pRunningTask->priority)
        {
            RescheduleRequest();
            needYield = true;
        }
    }

    SchedUnlock(lockState);

    if (needYield && ullPortInterruptNesting == 0)
    {
        SchedYield();
    }
}

void SchedShow(void)
{
    uint64_t uartState = uart_lock();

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

    uart_unlock(uartState);
}

void SchedSleepUntil(uint64_t wakeTimeMS)
{
    if (g_pRunningTask == NULL)
    {
        return;
    }

    uint64_t lockState = SchedLock();

    if (wakeTimeMS <= GetTimeMS())
    {
        SchedUnlock(lockState);
        return;
    }

    g_pRunningTask->wakeTimeMS = wakeTimeMS;
    g_pRunningTask->state = TASK_STATE_BLOCKED;

    SchedUnlock(lockState);

    SchedYield();
}
