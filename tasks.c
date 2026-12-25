#include <stdint.h>
#include <stddef.h>
#include "task.h"
#include "sched.h"


static uint32_t g_taskCount = 0;
struct TCB_s g_tasks[16];

volatile int g_currentTaskIdx = 0;

/* Interrupt nesting count, maintained by portASM.S. */
volatile uint64_t ullPortInterruptNesting = 0;

/* Critical section nesting count, saved/restored per task by portASM.S. */
volatile uint64_t ullCriticalNesting = 0;


#define portEL1                      ( ( StackType_t ) 0x04 )
#define portSP_EL0                   ( ( StackType_t ) 0x00 )
#define portSP_ELx                   ( ( StackType_t ) 0x01 )
#define portINITIAL_PSTATE           ( portEL1 | portSP_EL0 )

/*
 * Context frame size, in StackType_t words:
 *   Q0-Q31 (64), FPCR/FPSR (2), filler/critical-nesting (2),
 *   ELR/SPSR (2), X0-X30 + pad (32)
 */
#define INITIAL_FRAME_WORDS          102u
#define INITIAL_FRAME_ELR_INDEX      68u
#define INITIAL_FRAME_SPSR_INDEX     69u


StackType_t * InitializeStack( StackType_t * pxTopOfStack,
    TaskFunction_t pxTaskCode)
{
    pxTopOfStack = ( StackType_t * ) ( ( ( portPOINTER_SIZE_TYPE ) pxTopOfStack ) &
                                       ~( ( portPOINTER_SIZE_TYPE ) portBYTE_ALIGNMENT_MASK ) );

    pxTopOfStack -= INITIAL_FRAME_WORDS;

    for(uint32_t i = 0; i < INITIAL_FRAME_WORDS; i++)
    {
        pxTopOfStack[i] = 0;
    }

    pxTopOfStack[INITIAL_FRAME_ELR_INDEX] = ( StackType_t ) pxTaskCode;
    pxTopOfStack[INITIAL_FRAME_SPSR_INDEX] = portINITIAL_PSTATE;

    return pxTopOfStack;
}


TaskHandle_t TaskCreate(const char * name, uint32_t prio, TaskFunction_t pxTaskCode,
    StackType_t * const puxStackBuffer, const configSTACK_DEPTH_TYPE uxStackDepth)
{
    if(pxTaskCode == NULL || puxStackBuffer == NULL || uxStackDepth < 128u)
    {
        return NULL;
    }

    if(g_taskCount >= (sizeof(g_tasks) / sizeof(g_tasks[0])))
    {
        return NULL;
    }

    TaskHandle_t pNewTask = &g_tasks[g_taskCount];

    pNewTask->pxTopOfStack = NULL;
    pNewTask->pxStack = (StackType_t *)puxStackBuffer;
    pNewTask->pPrev = NULL;
    pNewTask->pNext = NULL;
    pNewTask->priority = prio;
    pNewTask->wakeTimeMS = 0;
    pNewTask->blocked = false;

    size_t nameIdx = 0;
    if(name != NULL)
    {
        for(; nameIdx < (configMAX_TASK_NAME_LEN - 1u) && name[nameIdx] != '\0'; nameIdx++)
        {
            pNewTask->pcTaskName[nameIdx] = name[nameIdx];
        }
    }
    pNewTask->pcTaskName[nameIdx] = '\0';

    for(size_t i = 0; i < uxStackDepth; i++)
    {
        puxStackBuffer[i] = 0;
    }

    StackType_t * pxTopOfStack;
    pxTopOfStack = &( pNewTask->pxStack[ uxStackDepth - ( configSTACK_DEPTH_TYPE ) 1 ] );
    pxTopOfStack = ( StackType_t * ) ( ( ( portPOINTER_SIZE_TYPE ) pxTopOfStack ) &
                                       ~( ( portPOINTER_SIZE_TYPE ) portBYTE_ALIGNMENT_MASK ) );

    pNewTask->pxTopOfStack = InitializeStack( pxTopOfStack, pxTaskCode );

    g_taskCount++;

    SchedulerAddTask(pNewTask);

    return pNewTask;
}


/*-----------------------------------------------------------*/

void EnterCritical( void )
{
    DISABLE_INTERRUPTS();
    ullCriticalNesting++;
}

void ExitCritical( void )
{
    if(ullCriticalNesting > 0)
    {
        ullCriticalNesting--;

        if( ullCriticalNesting == 0 )
        {
            ENABLE_INTERRUPTS();
        }
    }
}
