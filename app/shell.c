/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "shell.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "config.h"
#include "printf.h"
#include "sched.h"
#include "task.h"
#include "timer.h"
#include "uart.h"

/* ==========================================================================
 * MACROS
 * ========================================================================== */
#define SHELL_LINE_MAX 80U
#define SHELL_POLL_MS 10U
#define SHELL_STACK_DEPTH CONFIG_DEFAULT_TASK_STACK_WORDS

/* ==========================================================================
 * VARIABLES
 * ========================================================================== */
static StackType_t shellStack[SHELL_STACK_DEPTH];

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
static const char *shell_skip_spaces(const char *s)
{
    while ((*s == ' ') || (*s == '\t'))
    {
        s++;
    }
    return s;
}

static bool shell_command_matches(const char *line, const char *command, const char **args)
{
    const char *p = shell_skip_spaces(line);

    while (*command != '\0')
    {
        if (*p != *command)
        {
            return false;
        }
        p++;
        command++;
    }

    if ((*p != '\0') && (*p != ' ') && (*p != '\t'))
    {
        return false;
    }

    *args = shell_skip_spaces(p);
    return true;
}

static const char *shell_task_state_name(TaskState_t state)
{
    switch (state)
    {
        case TASK_STATE_READY:
            return "READY";
        case TASK_STATE_RUNNING:
            return "RUNNING";
        case TASK_STATE_BLOCKED:
            return "BLOCKED";
        case TASK_STATE_SUSPENDED:
            return "SUSPENDED";
        default:
            return "UNUSED";
    }
}

static void shell_print_tasks(void)
{
    TaskHandle_t tasks[CONFIG_MAX_TASKS];
    uint64_t lockState = sched_lock();
    size_t count = task_get_all(tasks, CONFIG_MAX_TASKS);

    printf("%-16s %-9s %4s %12s\r\n", "NAME", "STATE", "PRIO", "CPU TIME");
    for (size_t i = 0U; i < count; i++)
    {
        TaskHandle_t task = tasks[i];
        uint64_t cpuTicks = task_get_cpu_time_ticks(task);
        uint64_t cpuMs = (cpuTicks * 1000ULL) / (uint64_t)CONFIG_TICK_RATE_HZ;

        printf("%-16s %-9s %4u %9llu ms\r\n", task->pcTaskName, shell_task_state_name(task->state),
               (unsigned int)task->priority, (unsigned long long)cpuMs);
    }

    sched_unlock(lockState);
}

static void shell_execute(const char *line)
{
    const char *trimmed = shell_skip_spaces(line);
    const char *args;
    uint64_t state;

    if (*trimmed == '\0')
    {
        return;
    }

    if (shell_command_matches(line, "help", &args))
    {
        (void)args;
        uart_puts("Commands: help, echo <text>, ps, tasks, uptime, clear\r\n");
    }
    else if (shell_command_matches(line, "echo", &args))
    {
        state = uart_lock();
        printf("%s\r\n", args);
        uart_unlock(state);
    }
    else if (shell_command_matches(line, "ps", &args))
    {
        (void)args;
        shell_print_tasks();
    }
    else if (shell_command_matches(line, "tasks", &args))
    {
        (void)args;
        sched_show();
    }
    else if (shell_command_matches(line, "uptime", &args))
    {
        (void)args;
        state = uart_lock();
        printf("uptime: %llu ms (%llu ticks)\r\n", (unsigned long long)timer_get_time_ms(),
               (unsigned long long)timer_get_ticks());
        uart_unlock(state);
    }
    else if (shell_command_matches(line, "clear", &args))
    {
        (void)args;
        uart_puts("\x1b[2J\x1b[H");
    }
    else
    {
        state = uart_lock();
        printf("shell: unknown command: %s\r\n", trimmed);
        uart_unlock(state);
    }
}

static void shell_prompt(void)
{
    uart_puts("shell> ");
}

static void shell_task(void *pvParameters)
{
    (void)pvParameters;
    char line[SHELL_LINE_MAX];
    size_t length = 0U;
    bool skipNextLf = false;

    uart_puts("\r\nShell ready. Type 'help' for commands.\r\n");
    shell_prompt();

    while (1)
    {
        char c;

        if (!uart_try_getc(&c))
        {
            timer_msleep(SHELL_POLL_MS);
            continue;
        }

        if (c == '\r')
        {
            skipNextLf = true;
        }
        else if (c == '\n')
        {
            if (skipNextLf)
            {
                skipNextLf = false;
                continue;
            }
        }
        else
        {
            skipNextLf = false;
        }

        if ((c == '\r') || (c == '\n'))
        {
            uart_puts("\r\n");
            line[length] = '\0';
            shell_execute(line);
            length = 0U;
            shell_prompt();
            continue;
        }

        if ((c == '\b') || (c == 0x7F))
        {
            if (length > 0U)
            {
                length--;
                uart_puts("\b \b");
            }
            continue;
        }

        if ((c < 0x20) || (c > 0x7E))
        {
            continue;
        }

        if (length < (SHELL_LINE_MAX - 1U))
        {
            line[length++] = c;
            uart_putc(c);
        }
    }
}

int shell_create_task(void)
{
    /* Run the shell at idle priority so it only uses spare CPU time while
     * waiting for console input. */
    if (task_create("Shell", 5, shell_task, NULL, shellStack, SHELL_STACK_DEPTH) == NULL)
    {
        return -1;
    }
    return 0;
}
