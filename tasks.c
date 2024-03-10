#include <stdint.h>
#include "task.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

volatile TaskHandle_t pxCurrentTCB = 0;

static uint32_t g_taskCount = 0;
struct tskTaskControlBlock g_tasks[16];

volatile int g_currentTaskIdx = 0;


#define portEL1                      ( ( StackType_t ) 0x04 )
#define portSP_ELx                       ( ( StackType_t ) 0x01 )
#define portINITIAL_PSTATE           ( portEL1 | portSP_ELx )

/* Set to 1 to pend a context switch from an ISR. */
volatile uint64_t ullPortYieldRequired = 0;

/* Counts the interrupt nesting depth.  A context switch is only performed if
 * if the nesting depth is 0. */
volatile uint64_t ullPortInterruptNesting = 0;

/* For 32 priorities
*/
#define portPRIORITY_SHIFT            3
#define portMAX_BINARY_POINT_VALUE    2





#define STACK_CONTEXT_SIZE sizeof(StackContext_t)

StackType_t * InitializeStack( StackType_t * pxTopOfStack,
    TaskFunction_t pxTaskCode)
{
    //Empty context for X0-X31 and one pad
    for(int i = 0; i < 32; i++)
    {
        pxTopOfStack--;
        *pxTopOfStack = 0;
    }

    //ELR
    pxTopOfStack--;
    *pxTopOfStack = 0;
    
    //SPSR
    pxTopOfStack--;
    *pxTopOfStack = portINITIAL_PSTATE; 

    pxTopOfStack--;
    *pxTopOfStack = ( StackType_t ) pxTaskCode;
    
    return pxTopOfStack;
}


TaskHandle_t CreateTask(const char * name, TaskFunction_t pxTaskCode, 
    StackType_t * const puxStackBuffer, const configSTACK_DEPTH_TYPE uxStackDepth)
{
    TaskHandle_t pNewTask = &g_tasks[g_taskCount];

    for(size_t i = 0; i< uxStackDepth; i++)
    {
        puxStackBuffer[i]=0;
    }


    pNewTask->pxStack = (StackType_t*)puxStackBuffer;

    StackType_t * pxTopOfStack;
    pxTopOfStack = &( pNewTask->pxStack[ uxStackDepth - ( configSTACK_DEPTH_TYPE ) 1 ] );
    pxTopOfStack = ( StackType_t * ) ( ( ( portPOINTER_SIZE_TYPE ) pxTopOfStack ) & ( ~( ( portPOINTER_SIZE_TYPE ) portBYTE_ALIGNMENT_MASK ) ) );


    pNewTask->pxTopOfStack = pxTopOfStack;

    for(int i =0; i<32; i++)
    {
        pNewTask->pcTaskName[i]= name[i];
    }

    g_taskCount++;

    if(pxCurrentTCB == 0)
    {
        pxCurrentTCB = pNewTask;
    }

    pNewTask->pxTopOfStack = InitializeStack( pxTopOfStack, pxTaskCode);

    return pNewTask;

}

void resched(void)
{
    ullPortYieldRequired = 1;
}

void SwitchContext( void )
{
    g_currentTaskIdx = ((g_currentTaskIdx+1) % g_taskCount);
    pxCurrentTCB = &g_tasks[g_currentTaskIdx];
}


/*-----------------------------------------------------------*/

static uint32_t ulCriticalNesting  = 0;

void EnterCritical( void ) /* PRIVILEGED_FUNCTION */
{
    if(ulCriticalNesting == 0)
    {
        DISABLE_INTERRUPTS();
    }
    ulCriticalNesting++;
}

void ExitCritical( void ) /* PRIVILEGED_FUNCTION */
{
    ulCriticalNesting--;

    if( ulCriticalNesting == 0 )
    {
        ENABLE_INTERRUPTS();
    }
}

