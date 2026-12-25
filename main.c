#include <stdint.h>
#include "timer.h"
#include "printf.h"
#include "task.h"
#include "sched.h"

// #include <stdlib>

#define STACK_DEPTH 0x500u

static StackType_t task1Stack[STACK_DEPTH];
static StackType_t task2Stack[STACK_DEPTH];
static StackType_t task3Stack[STACK_DEPTH];

void task1(void)
{
    uint64_t a =0;
    while(1)
    {
       a++;
       EnterCritical();
       printf("Task 1: Seconds %u\r\n", (uint32_t)a);
       ExitCritical();
       sleep(1);
       //SchedShow();
    }

}


void task2(void)
{
    uint64_t b = 0;
    while(1)
    {
       b++;
       EnterCritical();
       printf("Task 2: Seconds %u\r\n", (uint32_t)b);
       ExitCritical();

       sleep(2);
       
       //SchedShow();
    }
}

void task3(void)
{
    uint64_t c = 0;
    while(1)
    {
       c++;
       EnterCritical();
       printf("Task 3: Seconds %u\r\n", (uint32_t)c);
       ExitCritical();

       sleep(3);
       //SchedShow();
    }
}

int main(void) 
{
    SchedulerInit();

    TaskCreate("Task1", 1, task1, task1Stack, STACK_DEPTH);
    TaskCreate("Task2", 2, task2, task2Stack, STACK_DEPTH);
    TaskCreate("Task3", 3, task3, task3Stack, STACK_DEPTH);

    SchedShow();
    TimerStart();
    SchedulerStart();

    
    //Should never get here
    printf("ERROR: something went wrong\r\n");

    return 0;
}

