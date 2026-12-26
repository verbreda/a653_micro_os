/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "sched.h"
#include "sched_internal.h"
#include <stddef.h>
#include <stdbool.h>
#include "config.h"
#include "panic.h"
#include "port.h"
#include "printf.h"
#include "task.h"
#include "task_queue.h"
#include "timer.h"
#include "uart.h"

/* ==========================================================================
 * TYPES
 * ========================================================================== */
typedef enum
{
    SCHEDULER_STATE_UNINITIALIZED = 0,
    SCHEDULER_STATE_INITIALIZED,
    SCHEDULER_STATE_RUNNING
} SchedulerState_t;

/* ==========================================================================
 * VARIABLES
 * ========================================================================== */
/* Set to 1 to pend a context switch from an ISR. */
volatile uint64_t ullPortYieldRequired = 0;

struct TCB_s *g_pRunningTask = NULL;
static TCBQueue_t g_readyQueue;
static TCBQueue_t g_blockedQueue;

static SchedulerState_t g_schedulerState = SCHEDULER_STATE_UNINITIALIZED;
static TaskHandle_t g_idleTask = NULL;

static StackType_t idleTaskStack[CONFIG_IDLE_STACK_WORDS];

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

int SchedulerInit(void)
{
    uint64_t lockState = SchedLock();

    if (g_schedulerState != SCHEDULER_STATE_UNINITIALIZED)
    {
        SchedUnlock(lockState);
        return -1;
    }

    g_pRunningTask = NULL;
    TaskQueueInit(&g_readyQueue);
    TaskQueueInit(&g_blockedQueue);
    g_idleTask = NULL;
    ullPortYieldRequired = 0;
    g_schedulerState = SCHEDULER_STATE_INITIALIZED;

    g_idleTask =
        TaskCreate("IdleTask", 0, SchedIdleTask, NULL, idleTaskStack, CONFIG_IDLE_STACK_WORDS);
    if (g_idleTask == NULL)
    {
        g_schedulerState = SCHEDULER_STATE_UNINITIALIZED;
        SchedUnlock(lockState);
        return -1;
    }

    SchedUnlock(lockState);
    return 0;
}

bool SchedulerIsInitialized(void)
{
    return g_schedulerState != SCHEDULER_STATE_UNINITIALIZED;
}

bool SchedulerIsIdleTask(TaskHandle_t xTask)
{
    return (g_idleTask != NULL) && (xTask == g_idleTask);
}

const char *SchedulerCurrentTaskName(void)
{
    if (g_pRunningTask == NULL)
    {
        return "(none)";
    }
    return g_pRunningTask->pcTaskName;
}

static void SchedRemoveFromQueues(struct TCB_s *pTask)
{
    TaskQueueRemove(&g_readyQueue, pTask);
    TaskQueueRemove(&g_blockedQueue, pTask);
}

bool SchedulerAddTask(struct TCB_s *pTask)
{
    if (pTask == NULL)
    {
        return false;
    }

    uint64_t lockState = SchedLock();

    pTask->pNext = NULL;
    pTask->state = TASK_STATE_READY;
    TaskQueueAdd(&g_readyQueue, pTask);

    /* If the scheduler is already running, a new higher-priority task
     * should preempt the current one at the next opportunity. */
    bool needYield = (g_schedulerState == SCHEDULER_STATE_RUNNING) && (g_pRunningTask != NULL) &&
                     (pTask->priority > g_pRunningTask->priority);
    if (needYield)
    {
        RescheduleRequest();
    }

    SchedUnlock(lockState);
    return needYield;
}

bool SchedulerPriorityChanged(struct TCB_s *pTask)
{
    if (pTask == NULL)
    {
        return false;
    }

    uint64_t lockState = SchedLock();

    if (pTask->state == TASK_STATE_READY)
    {
        TaskQueueRemove(&g_readyQueue, pTask);
        TaskQueueAdd(&g_readyQueue, pTask);
    }

    bool needYield = (g_schedulerState == SCHEDULER_STATE_RUNNING) && (g_pRunningTask != NULL) &&
                     (g_pRunningTask->state == TASK_STATE_RUNNING) &&
                     (g_readyQueue.pHead != NULL) &&
                     (g_readyQueue.pHead->priority > g_pRunningTask->priority);
    if (needYield)
    {
        RescheduleRequest();
    }

    SchedUnlock(lockState);
    return needYield;
}

void SchedulerRemoveTask(struct TCB_s *pTask)
{
    if (pTask == NULL)
    {
        return;
    }

    uint64_t lockState = SchedLock();
    SchedRemoveFromQueues(pTask);
    SchedUnlock(lockState);
}

void SchedulerStart(void)
{
    KERNEL_ASSERT(g_schedulerState == SCHEDULER_STATE_INITIALIZED,
                  "SchedulerStart requires SchedulerInit");

    uint64_t lockState = SchedLock();

    g_pRunningTask = TaskQueuePopHead(&g_readyQueue);
    if (g_pRunningTask != NULL)
    {
        g_pRunningTask->state = TASK_STATE_RUNNING;
        g_schedulerState = SCHEDULER_STATE_RUNNING;
    }

    SchedUnlock(lockState);

    if (g_pRunningTask == NULL)
    {
        panic("no runnable tasks");
    }

    StartFirstTask();
}

void RescheduleRequest(void)
{
    KERNEL_ASSERT(SchedulerIsInitialized(), "RescheduleRequest before SchedulerInit");
    ullPortYieldRequired = 1;
}

void SchedYield(void)
{
    KERNEL_ASSERT(g_schedulerState == SCHEDULER_STATE_RUNNING, "SchedYield before scheduler start");
    KERNEL_ASSERT(ullPortInterruptNesting == 0ULL, "SchedYield called from interrupt context");
    KERNEL_ASSERT(ullCriticalNesting == 0ULL, "SchedYield called inside critical section");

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
    uint64_t now = GetTicks();
    struct TCB_s *pT = g_blockedQueue.pHead;

    while (pT != NULL)
    {
        struct TCB_s *pNext = pT->pNext;

        if (now >= pT->wakeTimeTicks)
        {
            TaskQueueRemove(&g_blockedQueue, pT);
            pT->state = TASK_STATE_READY;
            pT->wakeTimeTicks = 0;
            TaskQueueAdd(&g_readyQueue, pT);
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
    uint64_t now = GetTicks();

    SchedCheckBlockedTasks();

    struct TCB_s *pPreviousRunningTask = g_pRunningTask;

    if (pPreviousRunningTask == NULL)
    {
        g_pRunningTask = TaskQueuePopHead(&g_readyQueue);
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
        TaskQueueAdd(&g_readyQueue, pPreviousRunningTask);
    }
    else if (pPreviousRunningTask->state == TASK_STATE_BLOCKED)
    {
        TaskCheckStackOverflow(pPreviousRunningTask);
        if (pPreviousRunningTask->wakeTimeTicks > now)
        {
            TaskQueueAdd(&g_blockedQueue, pPreviousRunningTask);
        }
        else
        {
            pPreviousRunningTask->state = TASK_STATE_READY;
            pPreviousRunningTask->wakeTimeTicks = 0;
            TaskQueueAdd(&g_readyQueue, pPreviousRunningTask);
        }
    }
    /* Deleted or suspended current tasks are not re-queued. */

    struct TCB_s *pNextRunningTask = TaskQueuePopHead(&g_readyQueue);
    if (pNextRunningTask == NULL)
    {
        /* Should not happen because the idle task is always runnable, but
         * keep the previous task running rather than leaving a dangling
         * pointer if it was requeued. */
        if (pPreviousRunningTask->state == TASK_STATE_READY)
        {
            TaskQueueRemove(&g_readyQueue, pPreviousRunningTask);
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

void SchedSleepUntilTicks(uint64_t wakeTimeTicks)
{
    KERNEL_ASSERT(SchedulerIsInitialized(), "SchedSleepUntilTicks before SchedulerInit");
    KERNEL_ASSERT(ullPortInterruptNesting == 0ULL, "blocking from interrupt context");
    KERNEL_ASSERT(ullCriticalNesting == 0ULL, "blocking inside critical section");

    if (g_pRunningTask == NULL)
    {
        return;
    }

    uint64_t lockState = SchedLock();

    if (wakeTimeTicks <= GetTicks())
    {
        SchedUnlock(lockState);
        return;
    }

    g_pRunningTask->wakeTimeTicks = wakeTimeTicks;
    g_pRunningTask->state = TASK_STATE_BLOCKED;

    SchedUnlock(lockState);

    SchedYield();
}

void SchedSleepUntil(uint64_t wakeTimeMS)
{
    uint64_t wakeTimeTicks = (wakeTimeMS * (uint64_t)CONFIG_TICK_RATE_HZ) / (uint64_t)1000;
    SchedSleepUntilTicks(wakeTimeTicks);
}
