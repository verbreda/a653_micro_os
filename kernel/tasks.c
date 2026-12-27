/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include <stddef.h>
#include "task.h"
#include "config.h"
#include "gic.h"
#include "panic.h"
#include "port.h"
#include "sched.h"
#include "sched_internal.h"
#include "timer.h"
#include "uart.h"

/* ==========================================================================
 * MACROS
 * ========================================================================== */
#define portEL1 ((StackType_t)0x04)
#define portSP_EL0 ((StackType_t)0x00)
#define portINITIAL_PSTATE (portEL1 | portSP_EL0)

/*
 * Context frame size/layout, in StackType_t words. Keep in sync with
 * arch/aarch64/portASM.S and kernel/port.h.
 */
#define INITIAL_FRAME_WORDS PORT_CONTEXT_FRAME_WORDS
#define INITIAL_FRAME_FPU_FLAG_INDEX PORT_CONTEXT_FRAME_FPU_FLAG_INDEX
#define INITIAL_FRAME_CRITICAL_INDEX PORT_CONTEXT_FRAME_CRITICAL_INDEX
#define INITIAL_FRAME_ELR_INDEX 68u
#define INITIAL_FRAME_SPSR_INDEX 69u
#define INITIAL_FRAME_X30_INDEX 70u
#define INITIAL_FRAME_X0_INDEX 100u

/* ==========================================================================
 * VARIABLES
 * ========================================================================== */
static struct TCB_s g_tasks[CONFIG_MAX_TASKS];

/* Interrupt nesting count, maintained by portASM.S. */
volatile uint64_t ullPortInterruptNesting = 0;

/* Critical section nesting count, saved/restored per task by portASM.S. */
volatile uint64_t ullCriticalNesting = 0;

/* Non-zero when the current task has opted into FP/SIMD context saving. */
volatile uint64_t ullPortTaskHasFPUContext = 0;

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
static void task_exit_trap(void)
{
    panic_fatal("task returned from entry point: %s", sched_current_task_name());
}

StackType_t *task_initialize_stack(StackType_t *pxTopOfStack, TaskFunction_t pxTaskCode,
                                   void *pvParameters)
{
    pxTopOfStack = (StackType_t *)(((portPOINTER_SIZE_TYPE)pxTopOfStack) &
                                   ~((portPOINTER_SIZE_TYPE)portBYTE_ALIGNMENT_MASK));

    pxTopOfStack -= INITIAL_FRAME_WORDS;

    for (uint32_t i = 0; i < INITIAL_FRAME_WORDS; i++)
    {
        pxTopOfStack[i] = 0;
    }

    pxTopOfStack[INITIAL_FRAME_FPU_FLAG_INDEX] = 0;
    pxTopOfStack[INITIAL_FRAME_CRITICAL_INDEX] = 0;
    pxTopOfStack[INITIAL_FRAME_ELR_INDEX] = (StackType_t)pxTaskCode;
    pxTopOfStack[INITIAL_FRAME_SPSR_INDEX] = portINITIAL_PSTATE;
    pxTopOfStack[INITIAL_FRAME_X30_INDEX] = (StackType_t)task_exit_trap;
    pxTopOfStack[INITIAL_FRAME_X0_INDEX] = (StackType_t)pvParameters;

    return pxTopOfStack;
}

TaskHandle_t task_create(const char *name, uint32_t prio, TaskFunction_t pxTaskCode,
                         void *pvParameters, StackType_t *const puxStackBuffer,
                         const configSTACK_DEPTH_TYPE uxStackDepth)
{
    if (!sched_is_initialized() || pxTaskCode == NULL || puxStackBuffer == NULL ||
        uxStackDepth < TASK_MIN_STACK_WORDS)
    {
        return NULL;
    }

    uint64_t lockState = sched_lock();

    TaskHandle_t pNewTask = NULL;
    for (size_t i = 0; i < CONFIG_MAX_TASKS; i++)
    {
        if (g_tasks[i].state == TASK_STATE_UNUSED)
        {
            pNewTask = &g_tasks[i];
            break;
        }
    }

    if (pNewTask == NULL)
    {
        sched_unlock(lockState);
        return NULL;
    }

    pNewTask->pxTopOfStack = NULL;
    pNewTask->pxStack = (StackType_t *)puxStackBuffer;
    pNewTask->pxStackTop = &pNewTask->pxStack[uxStackDepth];
    pNewTask->pNext = NULL;
    pNewTask->priority = prio;
    pNewTask->wakeTimeTicks = 0;
    pNewTask->cpuTimeTicks = 0;
    pNewTask->runStartTicks = 0;
    pNewTask->criticalSavedPriorityMask = CONFIG_GIC_PRIORITY_MASK_DEFAULT;
    pNewTask->state = TASK_STATE_READY;

    for (size_t i = 0; i < configMAX_TASK_NAME_LEN; i++)
    {
        pNewTask->pcTaskName[i] = '\0';
    }

    size_t nameIdx = 0;
    if (name != NULL)
    {
        for (; nameIdx < (configMAX_TASK_NAME_LEN - 1u) && name[nameIdx] != '\0'; nameIdx++)
        {
            pNewTask->pcTaskName[nameIdx] = name[nameIdx];
        }
    }
    pNewTask->pcTaskName[nameIdx] = '\0';

    for (size_t i = 0; i < uxStackDepth; i++)
    {
        puxStackBuffer[i] = TASK_STACK_FILL_PATTERN;
    }

    StackType_t *pxTopOfStack;
    pxTopOfStack = &(pNewTask->pxStack[uxStackDepth - (configSTACK_DEPTH_TYPE)1]);
    pxTopOfStack = (StackType_t *)(((portPOINTER_SIZE_TYPE)pxTopOfStack) &
                                   ~((portPOINTER_SIZE_TYPE)portBYTE_ALIGNMENT_MASK));

    pNewTask->pxTopOfStack = task_initialize_stack(pxTopOfStack, pxTaskCode, pvParameters);

    (void)sched_add_task(pNewTask);

    sched_unlock(lockState);

    return pNewTask;
}

void task_delete(TaskHandle_t xTask)
{
    KERNEL_ASSERT(sched_is_initialized(), "task_delete before sched_init");

    TaskHandle_t target = (xTask != NULL) ? xTask : g_pRunningTask;
    if (target == NULL)
    {
        return;
    }

    uint64_t lockState = sched_lock();

    if (target->state == TASK_STATE_UNUSED || sched_is_idle_task(target))
    {
        sched_unlock(lockState);
        return;
    }

    bool self = (target == g_pRunningTask);

    if (self)
    {
        target->state = TASK_STATE_UNUSED;
        target->wakeTimeTicks = 0;
        sched_unlock(lockState);

        sched_yield();

        /* A deleted task must never be resumed. */
        panic_halt();
    }

    sched_remove_task(target);
    target->state = TASK_STATE_UNUSED;
    target->wakeTimeTicks = 0;
    target->pxTopOfStack = NULL;

    sched_unlock(lockState);
}

void task_delete_self(void)
{
    task_delete(NULL);
}

void task_suspend(TaskHandle_t xTask)
{
    KERNEL_ASSERT(sched_is_initialized(), "task_suspend before sched_init");

    TaskHandle_t target = (xTask != NULL) ? xTask : g_pRunningTask;
    if (target == NULL)
    {
        return;
    }

    uint64_t lockState = sched_lock();

    if (target->state == TASK_STATE_UNUSED || target->state == TASK_STATE_SUSPENDED ||
        sched_is_idle_task(target))
    {
        sched_unlock(lockState);
        return;
    }

    bool self = (target == g_pRunningTask);

    if (self)
    {
        target->state = TASK_STATE_SUSPENDED;
        target->wakeTimeTicks = 0;
        sched_unlock(lockState);

        sched_yield();
        return;
    }

    sched_remove_task(target);
    target->state = TASK_STATE_SUSPENDED;
    target->wakeTimeTicks = 0;

    sched_unlock(lockState);
}

void task_resume(TaskHandle_t xTask)
{
    if (xTask == NULL)
    {
        return;
    }

    KERNEL_ASSERT(sched_is_initialized(), "task_resume before sched_init");

    bool needYield = false;
    uint64_t lockState = sched_lock();

    if (xTask->state == TASK_STATE_SUSPENDED)
    {
        xTask->wakeTimeTicks = 0;
        needYield = sched_add_task(xTask);
    }

    sched_unlock(lockState);

    if (needYield && ullPortInterruptNesting == 0)
    {
        sched_yield();
    }
}

void task_set_priority(TaskHandle_t xTask, uint32_t prio)
{
    KERNEL_ASSERT(sched_is_initialized(), "task_set_priority before sched_init");

    TaskHandle_t target = (xTask != NULL) ? xTask : g_pRunningTask;
    if (target == NULL)
    {
        return;
    }

    bool needYield = false;
    uint64_t lockState = sched_lock();

    if (target->state != TASK_STATE_UNUSED)
    {
        target->priority = prio;
        needYield = sched_priority_changed(target);
    }

    sched_unlock(lockState);

    if (needYield && ullPortInterruptNesting == 0)
    {
        sched_yield();
    }
}

void task_check_stack_overflow(TaskHandle_t xTask)
{
    if (xTask == NULL || xTask->state == TASK_STATE_UNUSED || xTask->pxStack == NULL ||
        xTask->pxStackTop == NULL)
    {
        return;
    }

    bool overflow = false;

    if (xTask->pxStack[0] != TASK_STACK_FILL_PATTERN)
    {
        overflow = true;
    }

    if (xTask->pxTopOfStack != NULL &&
        (xTask->pxTopOfStack < xTask->pxStack || xTask->pxTopOfStack >= xTask->pxStackTop))
    {
        overflow = true;
    }

    if (overflow)
    {
        task_stack_overflow_hook(xTask, xTask->pcTaskName);
    }
}

void task_uses_fpu(void)
{
    ullPortTaskHasFPUContext = 1;
}

size_t task_get_all(TaskHandle_t *pTasks, size_t maxTasks)
{
    if (pTasks == NULL)
    {
        return 0U;
    }

    uint64_t lockState = sched_lock();
    size_t count = 0U;

    for (size_t i = 0; (i < CONFIG_MAX_TASKS) && (count < maxTasks); i++)
    {
        if (g_tasks[i].state != TASK_STATE_UNUSED)
        {
            pTasks[count++] = &g_tasks[i];
        }
    }

    sched_unlock(lockState);
    return count;
}

uint64_t task_get_cpu_time_ticks(TaskHandle_t xTask)
{
    if ((xTask == NULL) || (xTask->state == TASK_STATE_UNUSED))
    {
        return 0ULL;
    }

    uint64_t lockState = sched_lock();
    uint64_t ticks = xTask->cpuTimeTicks;

    if ((xTask == g_pRunningTask) && (xTask->state == TASK_STATE_RUNNING))
    {
        uint64_t now = timer_get_ticks();
        if (now >= xTask->runStartTicks)
        {
            ticks += now - xTask->runStartTicks;
        }
    }

    sched_unlock(lockState);
    return ticks;
}

__attribute__((weak)) void task_stack_overflow_hook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;

    panic_fatal("stack overflow in task: %s", (pcTaskName != NULL) ? pcTaskName : "(null)");
}

void task_enter_critical(void)
{
#if CONFIG_ENABLE_ASSERTIONS
    uint64_t daif;
    __asm__ volatile("mrs %0, daif" : "=r"(daif));
    KERNEL_ASSERT((daif & (1ULL << 7)) == 0ULL,
                  "task_enter_critical called with interrupts already masked");
    KERNEL_ASSERT(ullPortInterruptNesting == 0ULL,
                  "task_enter_critical called from interrupt context");
#endif

    /* Mask lower/equal-priority interrupts via the GIC priority mask while
     * keeping higher-priority interrupts deliverable. Use DAIF as a local
     * guard around nesting/mask updates on this single-core system. */
    __asm__ volatile("msr daifset, #2" ::: "memory");
    __asm__ volatile("dsb sy" ::: "memory");
    __asm__ volatile("isb" ::: "memory");

    if (ullCriticalNesting == 0ULL)
    {
        uint32_t saved = gic_get_priority_mask();
        if (g_pRunningTask != NULL)
        {
            g_pRunningTask->criticalSavedPriorityMask = saved;
        }
        gic_set_priority_mask(CONFIG_GIC_CRITICAL_PRIORITY_MASK);
    }
    ullCriticalNesting++;

    __asm__ volatile("dsb sy" ::: "memory");
    __asm__ volatile("isb" ::: "memory");
    __asm__ volatile("msr daifclr, #2" ::: "memory");
}

void task_exit_critical(void)
{
    KERNEL_ASSERT(ullCriticalNesting > 0ULL,
                  "task_exit_critical without matching task_enter_critical");

    __asm__ volatile("msr daifset, #2" ::: "memory");
    __asm__ volatile("dsb sy" ::: "memory");
    __asm__ volatile("isb" ::: "memory");

    if (ullCriticalNesting > 0ULL)
    {
        ullCriticalNesting--;
        if (ullCriticalNesting == 0ULL)
        {
            uint32_t restore = CONFIG_GIC_PRIORITY_MASK_DEFAULT;
            if (g_pRunningTask != NULL)
            {
                restore = g_pRunningTask->criticalSavedPriorityMask;
            }
            gic_set_priority_mask(restore);
        }
    }

    __asm__ volatile("dsb sy" ::: "memory");
    __asm__ volatile("isb" ::: "memory");
    __asm__ volatile("msr daifclr, #2" ::: "memory");
}
