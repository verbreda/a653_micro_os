/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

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
#include "gic.h"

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
static void sched_idle_task(void *pvParameters)
{
    (void)pvParameters;

    while (1)
    {
        /* Idle waits for the next interrupt instead of busy-spinning. */
        __asm__ volatile("wfi" ::: "memory");
    }
}

static void sched_maybe_request_preempt_after_unlock(struct TCB_s *pNewTask, uint64_t previousDaif)
{
    /* Only request a yield when IRQs were enabled before the lock and a higher
     * priority ready task should preempt the currently running one. */
    bool irqsWereEnabled = ((previousDaif & (1ULL << 7)) == 0ULL);
    if (!irqsWereEnabled || pNewTask == NULL || g_schedulerState != SCHEDULER_STATE_RUNNING ||
        g_pRunningTask == NULL)
    {
        return;
    }

    if (g_pRunningTask->state == TASK_STATE_RUNNING &&
        pNewTask->priority > g_pRunningTask->priority)
    {
        sched_reschedule_request();
    }
}

static uint64_t sched_saved_critical_nesting(const struct TCB_s *pTask)
{
    if (pTask == NULL || pTask->pxTopOfStack == NULL)
    {
        return 0ULL;
    }
    /* pxTopOfStack points at the start of the saved frame (Q30 slot). */
    return (uint64_t)pTask->pxTopOfStack[PORT_CONTEXT_FRAME_CRITICAL_INDEX];
}

static void sched_apply_task_priority_mask(struct TCB_s *pTask)
{
    if (pTask == NULL)
    {
        gic_set_priority_mask(CONFIG_GIC_PRIORITY_MASK_DEFAULT);
        return;
    }

    if (pTask == g_pRunningTask)
    {
        /* Current running task uses live nesting count. */
        if (ullCriticalNesting > 0ULL)
        {
            gic_set_priority_mask(CONFIG_GIC_CRITICAL_PRIORITY_MASK);
        }
        else
        {
            gic_set_priority_mask(pTask->criticalSavedPriorityMask);
        }
        return;
    }

    if (sched_saved_critical_nesting(pTask) > 0ULL)
    {
        gic_set_priority_mask(CONFIG_GIC_CRITICAL_PRIORITY_MASK);
    }
    else
    {
        gic_set_priority_mask(pTask->criticalSavedPriorityMask);
    }
}

uint64_t sched_lock(void)
{
    uint64_t daif;
    __asm__ volatile("mrs %0, daif" : "=r"(daif)::"memory");
    DISABLE_INTERRUPTS();
    return daif;
}

void sched_unlock(uint64_t state)
{
    if ((state & (1ULL << 7)) == 0ULL)
    {
        ENABLE_INTERRUPTS();
    }
}

int sched_init(void)
{
    uint64_t lockState = sched_lock();

    if (g_schedulerState != SCHEDULER_STATE_UNINITIALIZED)
    {
        sched_unlock(lockState);
        return -1;
    }

    g_pRunningTask = NULL;
    task_queue_init(&g_readyQueue);
    task_queue_init(&g_blockedQueue);
    g_idleTask = NULL;
    ullPortYieldRequired = 0;
    g_schedulerState = SCHEDULER_STATE_INITIALIZED;

    g_idleTask =
        task_create("IdleTask", 0, sched_idle_task, NULL, idleTaskStack, CONFIG_IDLE_STACK_WORDS);
    if (g_idleTask == NULL)
    {
        g_schedulerState = SCHEDULER_STATE_UNINITIALIZED;
        sched_unlock(lockState);
        return -1;
    }

    sched_unlock(lockState);
    return 0;
}

bool sched_is_initialized(void)
{
    return g_schedulerState != SCHEDULER_STATE_UNINITIALIZED;
}

bool sched_is_idle_task(TaskHandle_t xTask)
{
    return (g_idleTask != NULL) && (xTask == g_idleTask);
}

const char *sched_current_task_name(void)
{
    if (g_pRunningTask == NULL)
    {
        return "(none)";
    }
    return g_pRunningTask->pcTaskName;
}

static void sched_remove_from_queues(struct TCB_s *pTask)
{
    task_queue_remove(&g_readyQueue, pTask);
    task_queue_remove(&g_blockedQueue, pTask);
}

bool sched_add_task(struct TCB_s *pTask)
{
    if (pTask == NULL)
    {
        return false;
    }

    uint64_t lockState = sched_lock();

    pTask->pNext = NULL;
    pTask->state = TASK_STATE_READY;
    task_queue_add(&g_readyQueue, pTask);

    /* If the scheduler is already running, a new higher-priority task
     * should preempt the current one at the next safe opportunity. */
    bool needYield = (g_schedulerState == SCHEDULER_STATE_RUNNING) && (g_pRunningTask != NULL) &&
                     (pTask->priority > g_pRunningTask->priority);

    sched_maybe_request_preempt_after_unlock(pTask, lockState);
    sched_unlock(lockState);
    return needYield;
}

bool sched_priority_changed(struct TCB_s *pTask)
{
    if (pTask == NULL)
    {
        return false;
    }

    uint64_t lockState = sched_lock();

    if (pTask->state == TASK_STATE_READY)
    {
        task_queue_remove(&g_readyQueue, pTask);
        task_queue_add(&g_readyQueue, pTask);
    }

    bool needYield = (g_schedulerState == SCHEDULER_STATE_RUNNING) && (g_pRunningTask != NULL) &&
                     (g_pRunningTask->state == TASK_STATE_RUNNING) &&
                     (g_readyQueue.pHead != NULL) &&
                     (g_readyQueue.pHead->priority > g_pRunningTask->priority);
    if (needYield)
    {
        sched_reschedule_request();
    }

    sched_unlock(lockState);
    return needYield;
}

void sched_remove_task(struct TCB_s *pTask)
{
    if (pTask == NULL)
    {
        return;
    }

    uint64_t lockState = sched_lock();
    sched_remove_from_queues(pTask);
    sched_unlock(lockState);
}

void sched_start(void)
{
    KERNEL_ASSERT(g_schedulerState == SCHEDULER_STATE_INITIALIZED,
                  "sched_start requires sched_init");

    uint64_t lockState = sched_lock();

    g_pRunningTask = task_queue_pop_head(&g_readyQueue);
    if (g_pRunningTask != NULL)
    {
        g_pRunningTask->state = TASK_STATE_RUNNING;
        g_pRunningTask->runStartTicks = timer_get_ticks();
        g_schedulerState = SCHEDULER_STATE_RUNNING;
    }

    sched_unlock(lockState);

    if (g_pRunningTask == NULL)
    {
        panic_fatal("no runnable tasks");
    }

    port_start_first_task();
}

void sched_reschedule_request(void)
{
    KERNEL_ASSERT(sched_is_initialized(), "sched_reschedule_request before sched_init");
    ullPortYieldRequired = 1;
}

void sched_yield(void)
{
    KERNEL_ASSERT(g_schedulerState == SCHEDULER_STATE_RUNNING,
                  "sched_yield before scheduler start");
    KERNEL_ASSERT(ullPortInterruptNesting == 0ULL, "sched_yield called from interrupt context");
    KERNEL_ASSERT(ullCriticalNesting == 0ULL, "sched_yield called inside critical section");

    /*
     * SVC #0 is a synchronous exception handled by SWIInterruptHandler
     * (ESR_EL1.EC == 0x15).  The memory clobber ensures task/queue state
     * updates are visible to the scheduler code that runs in the handler.
     */
    __asm__ volatile("svc #0" ::: "memory");
}

/* Move any blocked tasks whose wake-up time has elapsed to the ready queue.
 * Returns the number of tasks moved. */
int sched_check_blocked_tasks(void)
{
    uint64_t lockState = sched_lock();
    int moved = 0;
    uint64_t now = timer_get_ticks();
    struct TCB_s *pT = g_blockedQueue.pHead;

    while (pT != NULL)
    {
        struct TCB_s *pNext = pT->pNext;

        if (now >= pT->wakeTimeTicks)
        {
            task_queue_remove(&g_blockedQueue, pT);
            pT->state = TASK_STATE_READY;
            pT->wakeTimeTicks = 0;
            task_queue_add(&g_readyQueue, pT);
            moved++;
        }

        pT = pNext;
    }

    sched_unlock(lockState);
    return moved;
}

void sched_reschedule_now(void)
{
    uint64_t lockState = sched_lock();
    uint64_t now = timer_get_ticks();

    sched_check_blocked_tasks();

    struct TCB_s *pPreviousRunningTask = g_pRunningTask;

    if (pPreviousRunningTask == NULL)
    {
        g_pRunningTask = task_queue_pop_head(&g_readyQueue);
        if (g_pRunningTask != NULL)
        {
            g_pRunningTask->state = TASK_STATE_RUNNING;
            g_pRunningTask->runStartTicks = now;
        }
        sched_unlock(lockState);
        return;
    }

    if (now >= pPreviousRunningTask->runStartTicks)
    {
        pPreviousRunningTask->cpuTimeTicks += now - pPreviousRunningTask->runStartTicks;
    }
    pPreviousRunningTask->runStartTicks = now;

    if (pPreviousRunningTask->state == TASK_STATE_RUNNING)
    {
        task_check_stack_overflow(pPreviousRunningTask);
        pPreviousRunningTask->state = TASK_STATE_READY;
        task_queue_add(&g_readyQueue, pPreviousRunningTask);
    }
    else if (pPreviousRunningTask->state == TASK_STATE_BLOCKED)
    {
        task_check_stack_overflow(pPreviousRunningTask);
        if (pPreviousRunningTask->wakeTimeTicks > now)
        {
            task_queue_add(&g_blockedQueue, pPreviousRunningTask);
        }
        else
        {
            pPreviousRunningTask->state = TASK_STATE_READY;
            pPreviousRunningTask->wakeTimeTicks = 0;
            task_queue_add(&g_readyQueue, pPreviousRunningTask);
        }
    }
    /* Deleted or suspended current tasks are not re-queued. */

    struct TCB_s *pNextRunningTask = task_queue_pop_head(&g_readyQueue);
    if (pNextRunningTask == NULL)
    {
        /* Should not happen because the idle task is always runnable, but
         * keep the previous task running rather than leaving a dangling
         * pointer if it was requeued. */
        if (pPreviousRunningTask->state == TASK_STATE_READY)
        {
            task_queue_remove(&g_readyQueue, pPreviousRunningTask);
            pPreviousRunningTask->state = TASK_STATE_RUNNING;
        }
        sched_unlock(lockState);
        return;
    }

    task_check_stack_overflow(pNextRunningTask);
    pNextRunningTask->state = TASK_STATE_RUNNING;
    pNextRunningTask->runStartTicks = now;
    g_pRunningTask = pNextRunningTask;

    /* Apply the selected task's interrupt-priority mask before restoring its
     * context. This preserves per-task critical-section masking. */
    sched_apply_task_priority_mask(g_pRunningTask);

    sched_unlock(lockState);
}

void sched_show(void)
{
    KERNEL_ASSERT(sched_is_initialized(), "sched_show before sched_init");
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

void sched_sleep_until_ticks(uint64_t wakeTimeTicks)
{
    KERNEL_ASSERT(sched_is_initialized(), "sched_sleep_until_ticks before sched_init");
    KERNEL_ASSERT(ullPortInterruptNesting == 0ULL, "blocking from interrupt context");
    KERNEL_ASSERT(ullCriticalNesting == 0ULL, "blocking inside critical section");

    if (g_pRunningTask == NULL)
    {
        return;
    }

    uint64_t lockState = sched_lock();

    if (wakeTimeTicks <= timer_get_ticks())
    {
        sched_unlock(lockState);
        return;
    }

    g_pRunningTask->wakeTimeTicks = wakeTimeTicks;
    g_pRunningTask->state = TASK_STATE_BLOCKED;

    sched_unlock(lockState);

    sched_yield();
}

void sched_sleep_until(uint64_t wakeTimeMS)
{
    uint64_t wakeTimeTicks = (wakeTimeMS * (uint64_t)CONFIG_TICK_RATE_HZ) / (uint64_t)1000;
    sched_sleep_until_ticks(wakeTimeTicks);
}
