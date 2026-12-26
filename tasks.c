/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include <stddef.h>
#include "task.h"
#include "sched.h"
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
 * TYPES
 * ========================================================================== */
enum
{
    TASK_TABLE_SIZE = 16
};

/* ==========================================================================
 * VARIABLES
 * ========================================================================== */
static struct TCB_s g_tasks[TASK_TABLE_SIZE];

extern struct TCB_s *g_pRunningTask;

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
    DISABLE_INTERRUPTS();
    uart_puts("ERROR: Task returned from entry point: ");
    if (g_pRunningTask != NULL)
    {
        uart_puts(g_pRunningTask->pcTaskName);
    }
    uart_puts("\r\n");

    for (;;)
    {
        __asm__ volatile("wfi" ::: "memory");
    }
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
    if (pxTaskCode == NULL || puxStackBuffer == NULL || uxStackDepth < TASK_MIN_STACK_WORDS)
    {
        return NULL;
    }

    uint64_t lockState = SchedLock();

    TaskHandle_t pNewTask = NULL;
    for (size_t i = 0; i < TASK_TABLE_SIZE; i++)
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
    pNewTask->wakeTimeMS = 0;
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

    SchedulerAddTask(pNewTask);

    SchedUnlock(lockState);

    return pNewTask;
}

/*-----------------------------------------------------------*/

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

    DISABLE_INTERRUPTS();
    uart_puts("ERROR: Stack overflow in task: ");
    if (pcTaskName != NULL)
    {
        uart_puts(pcTaskName);
    }
    uart_puts("\r\n");

    for (;;)
    {
        __asm__ volatile("wfi" ::: "memory");
    }
}

/*-----------------------------------------------------------*/

void EnterCritical(void)
{
    DISABLE_INTERRUPTS();
    ullCriticalNesting++;
}

void ExitCritical(void)
{
    if (ullCriticalNesting > 0)
    {
        ullCriticalNesting--;

        if (ullCriticalNesting == 0)
        {
            ENABLE_INTERRUPTS();
        }
    }
}
