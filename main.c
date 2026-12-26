/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include "timer.h"
#include "printf.h"
#include "task.h"
#include "sched.h"
#include "uart.h"

/* ==========================================================================
 * MACROS
 * ========================================================================== */
#define STACK_DEPTH 0x500u

/* ==========================================================================
 * VARIABLES
 * ========================================================================== */
static StackType_t task1Stack[STACK_DEPTH];
static StackType_t task2Stack[STACK_DEPTH];
static StackType_t task3Stack[STACK_DEPTH];

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
void task1(void *pvParameters)
{
    (void)pvParameters;
    uint64_t a = 0;
    while (1)
    {
        a++;
        uint64_t state = uart_lock();
        printf("Task 1: Seconds %u\r\n", (uint32_t)a);
        uart_unlock(state);
        sleep(1);
    }
}

void task2(void *pvParameters)
{
    (void)pvParameters;
    uint64_t b = 0;
    while (1)
    {
        b++;
        uint64_t state = uart_lock();
        printf("Task 2: Seconds %u\r\n", (uint32_t)b);
        uart_unlock(state);

        sleep(2);
    }
}

void task3(void *pvParameters)
{
    (void)pvParameters;
    uint64_t c = 0;
    while (1)
    {
        c++;
        uint64_t state = uart_lock();
        printf("Task 3: Seconds %u\r\n", (uint32_t)c);
        uart_unlock(state);

        sleep(3);
    }
}

int main(void)
{
    SchedulerInit();

    TaskCreate("Task1", 1, task1, NULL, task1Stack, STACK_DEPTH);
    TaskCreate("Task2", 2, task2, NULL, task2Stack, STACK_DEPTH);
    TaskCreate("Task3", 3, task3, NULL, task3Stack, STACK_DEPTH);

    SchedShow();
    TimerStart();
    SchedulerStart();

    /* Should never get here. */
    printf("ERROR: something went wrong\r\n");

    return 0;
}
