/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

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
void app_task1(void *pvParameters)
{
    (void)pvParameters;
    uint64_t a = 0;
    while (1)
    {
        a++;
        uint64_t state = uart_lock();
        printf("Task 1: Seconds %u\r\n", (uint32_t)a);
        uart_unlock(state);
        timer_sleep(1);
    }
}

void app_task2(void *pvParameters)
{
    (void)pvParameters;
    uint64_t b = 0;
    while (1)
    {
        b++;
        uint64_t state = uart_lock();
        printf("Task 2: Seconds %u\r\n", (uint32_t)b);
        uart_unlock(state);

        timer_sleep(2);
    }
}

void app_task3(void *pvParameters)
{
    (void)pvParameters;
    uint64_t c = 0;
    while (1)
    {
        c++;
        uint64_t state = uart_lock();
        printf("Task 3: Seconds %u\r\n", (uint32_t)c);
        uart_unlock(state);

        timer_sleep(3);
    }
}

static int app_create_tasks(void)
{
    if (task_create("Task1", 1, app_task1, NULL, task1Stack, STACK_DEPTH) == NULL)
    {
        return -1;
    }
    if (task_create("Task2", 2, app_task2, NULL, task2Stack, STACK_DEPTH) == NULL)
    {
        return -1;
    }
    if (task_create("Task3", 3, app_task3, NULL, task3Stack, STACK_DEPTH) == NULL)
    {
        return -1;
    }
    return 0;
}

#ifdef __cplusplus
extern "C"
{
#endif

int main(void)
{
    platform_init();

    if (sched_init() != 0)
    {
        panic_fatal("sched_init failed");
    }

    if (app_create_tasks() != 0)
    {
        panic_fatal("failed to create application tasks");
    }

    sched_show();
    timer_start();
    sched_start();

    panic_fatal("scheduler returned unexpectedly");
}

#ifdef __cplusplus
}
#endif
