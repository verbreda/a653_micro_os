#include "sched.h"
#include <stddef.h>
#include "task.h"
#include "printf.h"
#include "uart.h"
#include "timer.h"
#include "aarch64.h"

/* Set to 1 to pend a context switch from an ISR. */
volatile uint64_t ullPortYieldRequired = 0;

typedef struct TCBQueue_s
{
    struct TCB_s *pHead;
} TCBQueue_t;

struct TCB_s * g_pRunningTask;
 TCBQueue_t g_readyQueue;
 TCBQueue_t g_blockedQueue;



static inline void SchedRemoveFromQueue(TCBQueue_t *pQueue, struct TCB_s * pTask);
static inline void SchedAddToQueue(TCBQueue_t *pQueue, struct TCB_s * pTask);
static inline struct TCB_s * SchedPopHead(TCBQueue_t *pQueue);


#define IDLE_STACK_DEPTH 0x200u

static StackType_t idleTaskStack[IDLE_STACK_DEPTH];
static void SchedIdleTask(void)
{
    while(1)
    {
    }
}

void SchedulerInit(void)
{
    g_pRunningTask = NULL;
    g_readyQueue.pHead = NULL;
    g_blockedQueue.pHead = NULL;


    TaskCreate("IdleTask", 0, SchedIdleTask, idleTaskStack, IDLE_STACK_DEPTH);
}

void SchedAddToQueue(TCBQueue_t *pQueue, struct TCB_s * pTask)
{
    pTask->pNext = NULL;
    
    if(pQueue->pHead == NULL)
    {
        pQueue->pHead = pTask;
    }
    else
    {
        struct TCB_s *pPrevTask = NULL;
        for(struct TCB_s *pT = pQueue->pHead; pT != NULL; pT = pT->pNext)
        {
            //Insert before
            if(pTask->priority > pT->priority)
            {
                pTask->pNext = pT;

                //Insert task before this one
                if(pPrevTask == NULL)
                {
                    pQueue->pHead = pTask;
                }
                else
                {
                    pPrevTask->pNext = pTask;
                }
                break;
            }
            //Else if end of list
            else if(pT->pNext == NULL)
            {
                pT->pNext = pTask;
                break;
            }
            pPrevTask = pT;
        }
    }
}

void SchedRemoveFromQueue(TCBQueue_t *pQueue, struct TCB_s * pTask)
{
    if(pQueue->pHead != NULL)
    {
        struct TCB_s *pPrevTask = NULL;
        for(struct TCB_s *pT = pQueue->pHead; pT != NULL; pT = pT->pNext)
        {
            if(pT == pTask)
            {
                if(pPrevTask == NULL)
                {
                    pQueue->pHead = pT->pNext;
                }
                else
                {
                    pPrevTask->pNext = pT->pNext;
                }
                pTask->pNext = NULL;
                break;
            }

            pPrevTask = pT;
        }
    }
}

struct TCB_s * SchedPopHead(TCBQueue_t *pQueue)
{
    struct TCB_s * pRetVal = pQueue->pHead;
    if(pRetVal != NULL)
    {
        pQueue->pHead = pRetVal->pNext;
        pRetVal->pNext = NULL;
    }
    return pRetVal;
}

void SchedulerAddTask(struct TCB_s *pTask)
{
    pTask->pNext = NULL;

    if(g_pRunningTask == NULL)
    {
        g_pRunningTask = pTask;
    }
    else
    {
        SchedAddToQueue(&g_readyQueue, pTask);
    }
}



void SchedulerStart(void)
{
    StartFirstTask();
}

void RescheduleRequest(void)
{
    ullPortYieldRequired = 1;
}

void SchedCheckBlockedTasks(void)
{
    //Check if blocked tasks need to be moved to ready list
    struct TCB_s *pT = g_blockedQueue.pHead;

    while(pT != NULL)
    {
        if(GetTimeMS() > pT->wakeTimeMS)
        {
            struct TCB_s *pMoveTask = pT;
            pT = pT->pNext;

            SchedRemoveFromQueue(&g_blockedQueue, pMoveTask);
            SchedAddToQueue(&g_readyQueue, pMoveTask);
        }
        else
        {
            pT = pT->pNext;
        }
    }
}

void RescheduleNow(void)
{
    SchedCheckBlockedTasks();
    
    struct TCB_s * pNextRunningTask = SchedPopHead(&g_readyQueue);

    if(pNextRunningTask == NULL)
    {
        return;
    }

    struct TCB_s *pPreviousRunningTask = g_pRunningTask;

    if(pPreviousRunningTask->wakeTimeMS > GetTimeMS())
    {
        SchedAddToQueue(&g_blockedQueue, pPreviousRunningTask);
    }
    else
    {
        SchedAddToQueue(&g_readyQueue, pPreviousRunningTask);
    }

    uart_puts("Scheduling ");
    uart_puts(pNextRunningTask->pcTaskName);
    uart_puts(" \r\n");

    g_pRunningTask = pNextRunningTask;
}

void SchedShow(void)
{
    printf("------------------------------------------------------------\r\n");
    printf("Running task: \"%s\"\r\n", g_pRunningTask->pcTaskName);
    printf("Ready tasks: ");
    for(struct TCB_s *pT = g_readyQueue.pHead; pT != NULL; pT = pT->pNext)
    {
        printf("\"%s\", ", pT->pcTaskName);
    }
    printf("\r\n");
    printf("Blocked tasks: ");
    for(struct TCB_s *pT = g_blockedQueue.pHead; pT != NULL; pT = pT->pNext)
    {
        printf("\"%s\", ", pT->pcTaskName);
    }
    printf("\r\n");
    printf("------------------------------------------------------------\r\n");
}

void SchedSleepUntil(uint64_t wakeTimeMS)
{
    g_pRunningTask->wakeTimeMS = wakeTimeMS;
    ullPortYieldRequired = 1;
    while(GetTimeMS() < wakeTimeMS)
    {
        wfi();
    }
}