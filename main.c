#include <stdint.h>
#include "timer.h"
#include "printf.h"
#include "task.h"


#include <cstdlib>

#define STACK_DEPTH 0x100u

static StackType_t task1Stack[STACK_DEPTH];
static StackType_t task2Stack[STACK_DEPTH];

void task1(void)
{
    static uint64_t a =0;
    while(1)
    {
       a++;
       EnterCritical();
       printf("Task 1 Seconds %u\r\n", (uint32_t)a);
       ExitCritical();
       sleep(1);
    }

}
void task2(void)
{
    static uint64_t b =0;
    while(1)
    {
       b++;
       EnterCritical();
       printf("Task 2 Seconds %u\r\n", (uint32_t)b);
       ExitCritical();
       sleep(1);
    }
}

int main(void) 
{
    CreateTask("task 1", task1, task1Stack, STACK_DEPTH);
    CreateTask("task 2", task2, task2Stack, STACK_DEPTH);


    TimerStart();
    StartScheduler();

    
    //Should never get here
    printf("ERROR: something went wrong\r\n");

    return 0;
}

