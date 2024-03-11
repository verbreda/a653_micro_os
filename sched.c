#include "sched.h"
#include <stddef.h>
#include "task.h"
#include "printf.h"
#include "uart.h"

/* Set to 1 to pend a context switch from an ISR. */
volatile uint64_t ullPortYieldRequired = 0;

struct TCB_s *g_pRunningTask = NULL;
static struct TCB_s *g_pReadyTasks = NULL;
static struct TCB_s *g_pBlockedTasks = NULL;


void SchedulerAddTask(struct TCB_s *pTask)
{
    pTask->pNext = NULL;

    if(g_pRunningTask == NULL)
    {
        g_pRunningTask = pTask;
    }
    else
    {
        SchedulerAddReadyTask(pTask);
    }
}


void SchedulerAddReadyTask(struct TCB_s *pTask)
{
    pTask->pNext = NULL;
    
    if(g_pReadyTasks == NULL)
    {
        g_pReadyTasks = pTask;
    }
    else
    {
        struct TCB_s *pPrevTask = NULL;
        for(struct TCB_s *pT = g_pReadyTasks; pT != NULL; pT = pT->pNext)
        {
            //Insert before
            if(pTask->priority > pT->priority)
            {
                pTask->pNext = pT;

                //Insert task before this one
                if(pPrevTask == NULL)
                {
                    g_pReadyTasks = pTask;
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
        }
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


void RescheduleNow(void)
{
    if(g_pReadyTasks != NULL)
    {
        struct TCB_s *pPreviousRunningTask = g_pRunningTask;

        g_pRunningTask = g_pReadyTasks;

        if(g_pReadyTasks->pNext != NULL)
        {
            g_pReadyTasks = g_pReadyTasks->pNext;
        }
        else
        {
            g_pReadyTasks = NULL;
        }

        SchedulerAddReadyTask(pPreviousRunningTask);
    }
}

void SchedShow(void)
{
    printf("Running task: \"%s\"\r\n", g_pRunningTask->pcTaskName);
    printf("Ready tasks: ");
    for(struct TCB_s *pT = g_pReadyTasks; pT != NULL; pT = pT->pNext)
    {
        
        printf("\"%s\", ", pT->pcTaskName);
    }
    printf("\r\n");
}