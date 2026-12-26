/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include <stddef.h>
#include "task.h"
#include "config.h"
#include "panic.h"
#include "port.h"
#include "sched.h"
#include "sched_internal.h"
#include "uart.h"

/* ==========================================================================
 * MACROS
 * ========================================================================== */
#define portEL1 ((StackType_t)0x04)
#define portSP_EL0 ((StackType_t)0x00)
#define portSP_ELx ((StackType_t)0x01)
#define portINITIAL_PSTATE (portEL1 | portSP_EL0)

/*
 * Context frame size, in StackType_t words:
 *   Q0-Q31 (64), FPCR/FPSR (2), FPU-flag/critical-nesting (2),
 *   ELR/SPSR (2), X0-X30 + pad (32)
 */
#define INITIAL_FRAME_WORDS 102u
#define INITIAL_FRAME_FPU_FLAG_INDEX 66u
#define INITIAL_FRAME_CRITICAL_INDEX 67u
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
static void TaskExitTrap(void)
{
    panic("task returned from entry point: %s", SchedulerCurrentTaskName());
}

StackType_t *InitializeStack(StackType_t *pxTopOfStack, TaskFunction_t pxTaskCode,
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
    pxTopOfStack[INITIAL_FRAME_X30_INDEX] = (StackType_t)TaskExitTrap;
    pxTopOfStack[INITIAL_FRAME_X0_INDEX] = (StackType_t)pvParameters;

    return pxTopOfStack;
}

TaskHandle_t TaskCreate(const char *name, uint32_t prio, TaskFunction_t pxTaskCode,
                        void *pvParameters, StackType_t *const puxStackBuffer,
                        const configSTACK_DEPTH_TYPE uxStackDepth)
{
    if (!SchedulerIsInitialized() || pxTaskCode == NULL || puxStackBuffer == NULL ||
        uxStackDepth < TASK_MIN_STACK_WORDS)
    {
        return NULL;
    }

    uint64_t lockState = SchedLock();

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
        SchedUnlock(lockState);
        return NULL;
    }

    pNewTask->pxTopOfStack = NULL;
    pNewTask->pxStack = (StackType_t *)puxStackBuffer;
    pNewTask->pxStackTop = &pNewTask->pxStack[uxStackDepth];
    pNewTask->pPrev = NULL;
    pNewTask->pNext = NULL;
    pNewTask->priority = prio;
    pNewTask->wakeTimeTicks = 0;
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

    pNewTask->pxTopOfStack = InitializeStack(pxTopOfStack, pxTaskCode, pvParameters);

    (void)SchedulerAddTask(pNewTask);

    SchedUnlock(lockState);

    return pNewTask;
}

void TaskDelete(TaskHandle_t xTask)
{
    KERNEL_ASSERT(SchedulerIsInitialized(), "TaskDelete before SchedulerInit");

    TaskHandle_t target = (xTask != NULL) ? xTask : g_pRunningTask;
    if (target == NULL)
    {
        return;
    }

    uint64_t lockState = SchedLock();

    if (target->state == TASK_STATE_UNUSED || SchedulerIsIdleTask(target))
    {
        SchedUnlock(lockState);
        return;
    }

    bool self = (target == g_pRunningTask);

    if (self)
    {
        target->state = TASK_STATE_UNUSED;
        target->wakeTimeTicks = 0;
        SchedUnlock(lockState);

        SchedYield();

        /* A deleted task must never be resumed. */
        halt();
    }

    SchedulerRemoveTask(target);
    target->state = TASK_STATE_UNUSED;
    target->wakeTimeTicks = 0;
    target->pxTopOfStack = NULL;

    SchedUnlock(lockState);
}

void TaskDeleteSelf(void)
{
    TaskDelete(NULL);
}

void TaskSuspend(TaskHandle_t xTask)
{
    KERNEL_ASSERT(SchedulerIsInitialized(), "TaskSuspend before SchedulerInit");

    TaskHandle_t target = (xTask != NULL) ? xTask : g_pRunningTask;
    if (target == NULL)
    {
        return;
    }

    uint64_t lockState = SchedLock();

    if (target->state == TASK_STATE_UNUSED || target->state == TASK_STATE_SUSPENDED ||
        SchedulerIsIdleTask(target))
    {
        SchedUnlock(lockState);
        return;
    }

    bool self = (target == g_pRunningTask);

    if (self)
    {
        target->state = TASK_STATE_SUSPENDED;
        target->wakeTimeTicks = 0;
        SchedUnlock(lockState);

        SchedYield();
        return;
    }

    SchedulerRemoveTask(target);
    target->state = TASK_STATE_SUSPENDED;
    target->wakeTimeTicks = 0;

    SchedUnlock(lockState);
}

void TaskResume(TaskHandle_t xTask)
{
    if (xTask == NULL)
    {
        return;
    }

    KERNEL_ASSERT(SchedulerIsInitialized(), "TaskResume before SchedulerInit");

    bool needYield = false;
    uint64_t lockState = SchedLock();

    if (xTask->state == TASK_STATE_SUSPENDED)
    {
        xTask->wakeTimeTicks = 0;
        needYield = SchedulerAddTask(xTask);
    }

    SchedUnlock(lockState);

    if (needYield && ullPortInterruptNesting == 0)
    {
        SchedYield();
    }
}

void TaskSetPriority(TaskHandle_t xTask, uint32_t prio)
{
    KERNEL_ASSERT(SchedulerIsInitialized(), "TaskSetPriority before SchedulerInit");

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
        needYield = SchedulerPriorityChanged(target);
    }

    SchedUnlock(lockState);

    if (needYield && ullPortInterruptNesting == 0)
    {
        SchedYield();
    }
}

void TaskCheckStackOverflow(TaskHandle_t xTask)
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
        vApplicationStackOverflowHook(xTask, xTask->pcTaskName);
    }
}

void TaskUsesFPU(void)
{
    ullPortTaskHasFPUContext = 1;
}

__attribute__((weak)) void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;

    panic("stack overflow in task: %s", (pcTaskName != NULL) ? pcTaskName : "(null)");
}

void EnterCritical(void)
{
#if CONFIG_ENABLE_ASSERTIONS
    uint64_t daif;
    __asm__ volatile("mrs %0, daif" : "=r"(daif));
    KERNEL_ASSERT((daif & (1ULL << 7)) == 0ULL,
                  "EnterCritical called with interrupts already masked");
    KERNEL_ASSERT(ullPortInterruptNesting == 0ULL, "EnterCritical called from interrupt context");
#endif

    DISABLE_INTERRUPTS();
    ullCriticalNesting++;
}

void ExitCritical(void)
{
    KERNEL_ASSERT(ullCriticalNesting > 0ULL, "ExitCritical without matching EnterCritical");

    if (ullCriticalNesting > 0)
    {
        ullCriticalNesting--;

        if (ullCriticalNesting == 0)
        {
            ENABLE_INTERRUPTS();
        }
    }
}
