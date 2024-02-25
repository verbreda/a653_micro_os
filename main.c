#include <stdint.h>
#include "board.h"
#include "gic_v3.h"
#include "aarch64.h"
#include "uart.h"
#include "timer.h"

#include "printf.h"
#include "task.h"


extern uint8_t _heap_start[];
extern uint8_t _heap_end[];

__attribute__((weak)) void* _sbrk ( int32_t incr )
{
  static uint8_t *heap = NULL;
  uint8_t *prev_heap;
  static uint8_t *HeapEndPtr = (uint8_t *)&_heap_end;
  void* Status;

  if (heap == NULL) {
    heap = (uint8_t *)&_heap_start;
  }
  prev_heap = heap;

  	if (((heap + incr) <= HeapEndPtr) && (prev_heap != NULL)) {
  heap += incr;
	  Status = (void*) ((void *)prev_heap);
  	} else {
	  Status = (void*) -1;
  }

  return Status;
}


#include <stdlib.h>

#define STACK_DEPTH 0x100u

static StackType_t task1Stack[STACK_DEPTH];
static StackType_t task2Stack[STACK_DEPTH];

void task1(void)
{
    vPortTaskUsesFPU();

    //Idle task
    static uint64_t a =0;
    while(1)
    {
       a++;
       portDISABLE_INTERRUPTS();
       printf("Task 1 Seconds %u\r\n", (uint32_t)a);
       portENABLE_INTERRUPTS();
       sleep(1);
    }

}
void task2(void)
{
    vPortTaskUsesFPU();

    //Idle task
    static uint64_t b =0;
    while(1)
    {
       b++;
       portDISABLE_INTERRUPTS();
       printf("Task 2 Seconds %u\r\n", (uint32_t)b);
       portENABLE_INTERRUPTS();
       sleep(1);
    }
}

int main(void) 
{
    vPortTaskUsesFPU();

    CreateTask("task 1", task1, task1Stack, STACK_DEPTH);
    CreateTask("task 2", task2, task2Stack, STACK_DEPTH);


    TimerStart();
    vPortRestoreTaskContext();

    

    //Idle task
    static uint32_t a =0;
    while(1)
    {
       a++;
       portDISABLE_INTERRUPTS();
       printf("Seconds %u\r\n", (uint32_t)a);
       portENABLE_INTERRUPTS();
       sleep(1);
    }
    return 0;
}


