/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include "config.h"
#include "panic.h"
#include "platform.h"
#include "printf.h"
#include "sched.h"
#include "task.h"
#include "timer.h"
#include "uart.h"

/* ==========================================================================
 * MACROS
 * ========================================================================== */
#define STACK_DEPTH CONFIG_DEFAULT_TASK_STACK_WORDS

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

static int app_create_tasks(void)
{
    if (TaskCreate("Task1", 1, task1, NULL, task1Stack, STACK_DEPTH) == NULL)
    {
        return -1;
    }
    if (TaskCreate("Task2", 2, task2, NULL, task2Stack, STACK_DEPTH) == NULL)
    {
        return -1;
    }
    if (TaskCreate("Task3", 3, task3, NULL, task3Stack, STACK_DEPTH) == NULL)
    {
        return -1;
    }
    return 0;
}

int main(void)
{
    platform_init();

    if (SchedulerInit() != 0)
    {
        panic("SchedulerInit failed");
    }

    if (app_create_tasks() != 0)
    {
        panic("failed to create application tasks");
    }

    SchedShow();
    TimerStart();
    SchedulerStart();

    panic("scheduler returned unexpectedly");
}
