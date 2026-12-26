/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#ifndef INC_TASK_H
#define INC_TASK_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "config.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * MACROS
 * ========================================================================== */
/*
 * DAIF bit masks for MSR DAIFSet/DAIFClr:
 *   bit 3 = D (debug), bit 2 = A (SError), bit 1 = I (IRQ), bit 0 = F (FIQ).
 * Mask #2 therefore controls IRQ masking only; the DSB/ISB pair makes the
 * mask change visible before subsequent instructions execute.
 */

/**
 * @brief Mask IRQ exceptions by setting PSTATE.DAIF.I.
 */
#define DISABLE_INTERRUPTS()                                                                       \
    __asm volatile("MSR DAIFSET, #2" ::: "memory");                                                \
    __asm volatile("DSB SY");                                                                      \
    __asm volatile("ISB SY");

/**
 * @brief Unmask IRQ exceptions by clearing PSTATE.DAIF.I.
 */
#define ENABLE_INTERRUPTS()                                                                        \
    __asm volatile("MSR DAIFCLR, #2" ::: "memory");                                                \
    __asm volatile("DSB SY");                                                                      \
    __asm volatile("ISB SY");

#define configMAX_TASK_NAME_LEN CONFIG_MAX_TASK_NAME_LEN
#define configTICK_RATE_HZ CONFIG_TICK_RATE_HZ
#define TASK_MIN_STACK_WORDS CONFIG_MIN_STACK_WORDS

#define configSTACK_DEPTH_TYPE StackType_t

/** Fill pattern used for unallocated task-stack words and canary checks. */
#define TASK_STACK_FILL_PATTERN ((StackType_t)0xA5A5A5A5A5A5A5A5ULL)

#define portSTACK_GROWTH (-1)
#define portTICK_PERIOD_MS ((TickType_t)1000 / configTICK_RATE_HZ)
#define portBYTE_ALIGNMENT 16
#define portPOINTER_SIZE_TYPE uint64_t

#if portBYTE_ALIGNMENT == 32
#define portBYTE_ALIGNMENT_MASK (0x001f)
#elif portBYTE_ALIGNMENT == 16
#define portBYTE_ALIGNMENT_MASK (0x000f)
#elif portBYTE_ALIGNMENT == 8
#define portBYTE_ALIGNMENT_MASK (0x0007)
#elif portBYTE_ALIGNMENT == 4
#define portBYTE_ALIGNMENT_MASK (0x0003)
#elif portBYTE_ALIGNMENT == 2
#define portBYTE_ALIGNMENT_MASK (0x0001)
#elif portBYTE_ALIGNMENT == 1
#define portBYTE_ALIGNMENT_MASK (0x0000)
#else /* if portBYTE_ALIGNMENT == 32 */
#error "Invalid portBYTE_ALIGNMENT definition"
#endif /* if portBYTE_ALIGNMENT == 32 */

/** Port macro for FreeRTOS-style explicit FPU opt-in. */
#define portTASK_USES_FLOATING_POINT() task_uses_fpu()

/* ==========================================================================
 * TYPES
 * ========================================================================== */
/** @brief Scheduler tick count type. */
typedef uint64_t TickType_t;

/**
 * @brief Task entry point function type.
 * @param pvParameters Task-specific argument passed in X0 at task entry.
 */
typedef void (*TaskFunction_t)(void *);

/** @brief Task stack word type and context-frame element type. */
typedef uint64_t StackType_t;

/**
 * @brief Task execution state stored in the TCB.
 */
typedef enum
{
    TASK_STATE_UNUSED = 0, /**< TCB slot is free and can be reused. */
    TASK_STATE_READY,      /**< Task is on the ready queue. */
    TASK_STATE_RUNNING,    /**< Task is currently selected to run. */
    TASK_STATE_BLOCKED,    /**< Task is sleeping until wakeTimeTicks. */
    TASK_STATE_SUSPENDED   /**< Task is suspended and not queued. */
} TaskState_t;

/**
 * @brief Task control block.
 */
typedef struct TCB_s
{
    volatile StackType_t *pxTopOfStack; /**< Saved SP/TOP OF STACK. MUST BE FIRST. */
    StackType_t *pxStack;               /**< Lowest address of the task stack. */
    StackType_t *pxStackTop;            /**< Exclusive end address of the task stack. */

    char pcTaskName[configMAX_TASK_NAME_LEN];

    struct TCB_s *pPrev;
    struct TCB_s *pNext;
    uint32_t priority;
    uint64_t wakeTimeTicks;
    uint64_t cpuTimeTicks;  /**< Cumulative ticks spent running. */
    uint64_t runStartTicks; /**< Tick count when the task last became running. */
    TaskState_t state;
} TCB_t, *TaskHandle_t;

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Create a statically allocated task and add it to the ready queue.
 *
 * The caller owns the stack buffer for the lifetime of the task (and for the
 * lifetime of the TCB slot if the task is later deleted and the slot reused).
 * Stack memory is filled with TASK_STACK_FILL_PATTERN and checked for
 * overflow at context switches.
 *
 * @param name Human-readable task name (truncated to fit the TCB).
 * @param prio Task priority; higher numeric values run first.
 * @param pxTaskCode Entry point of the task function.
 * @param pvParameters Argument passed to pxTaskCode in X0.
 * @param puxStackBuffer Caller-provided stack buffer (StackType_t words).
 * @param uxStackDepth Size of the stack buffer in StackType_t words; must be
 *        at least TASK_MIN_STACK_WORDS.
 * Returns NULL if called before sched_init(), for invalid arguments, or if
 * all CONFIG_MAX_TASKS slots are in use.
 * @return Pointer to the new task's TCB, or NULL on failure.
 */
TaskHandle_t task_create(const char *name, uint32_t prio, TaskFunction_t pxTaskCode,
                         void *pvParameters, StackType_t *const puxStackBuffer,
                         const configSTACK_DEPTH_TYPE uxStackDepth);

/**
 * @brief Delete a task and free its TCB slot.
 *
 * The task is removed from all scheduler queues and its TCB state becomes
 * TASK_STATE_UNUSED so a later task_create() can reuse the slot. The task's
 * stack buffer is supplied by the caller and is not freed by this function.
 * The idle task cannot be deleted. Passing NULL deletes the current task,
 * which switches away and never returns.
 *
 * @param xTask Task to delete, or NULL for the currently running task.
 */
void task_delete(TaskHandle_t xTask);

/**
 * @brief Delete the currently running task (equivalent to task_delete(NULL)).
 */
void task_delete_self(void);

/**
 * @brief Suspend a task so it will not be scheduled until resumed.
 *
 * The idle task cannot be suspended. Passing NULL suspends the current task
 * and switches away; the call returns when the task is later resumed.
 * Suspending a sleeping task removes it from the blocked queue.
 *
 * @param xTask Task to suspend, or NULL for the currently running task.
 */
void task_suspend(TaskHandle_t xTask);

/**
 * @brief Resume a previously suspended task.
 *
 * If xTask is not suspended this function has no effect. Resuming a task with
 * a higher priority than the running task requests a reschedule.
 *
 * @param xTask Task to resume.
 */
void task_resume(TaskHandle_t xTask);

/**
 * @brief Change a task's priority.
 *
 * If the task is ready it is reinserted in priority order. If the change
 * makes another ready task higher priority than the running task, a
 * reschedule is requested.
 *
 * @param xTask Task whose priority changes, or NULL for the current task.
 * @param prio New priority; higher numeric values run first.
 */
void task_set_priority(TaskHandle_t xTask, uint32_t prio);

/**
 * @brief Check a task's stack canary and saved stack pointer for overflow.
 *
 * Invokes task_stack_overflow_hook() if the stack canary at the bottom
 * of the task stack was overwritten or if the saved stack pointer is outside
 * the task stack bounds.
 *
 * @param xTask Task to check.
 */
void task_check_stack_overflow(TaskHandle_t xTask);

/**
 * @brief Mark the currently running task as using FP/SIMD registers.
 *
 * Context switches skip saving/restoring Q0-Q31, FPCR, and FPSR for tasks
 * that never call this function. A task must call task_uses_fpu() before it
 * executes any floating-point or SIMD instruction.
 */
void task_uses_fpu(void);

/**
 * @brief Collect handles for all tasks currently occupying a TCB slot.
 *
 * Tasks in TASK_STATE_UNUSED slots are skipped. The caller must provide a
 * buffer large enough for up to maxTasks entries and must not retain handles
 * after the corresponding task may be deleted and its slot reused.
 *
 * @param pTasks Destination array for task handles.
 * @param maxTasks Maximum number of handles to store.
 * @return Number of task handles written to pTasks.
 */
size_t task_get_all(TaskHandle_t *pTasks, size_t maxTasks);

/**
 * @brief Get the cumulative CPU time a task has run for, in timer ticks.
 *
 * For the currently running task, time elapsed since it last started is
 * included. The tick count can be converted to milliseconds using
 * CONFIG_TICK_RATE_HZ.
 *
 * @param xTask Task handle to query.
 * @return CPU time in ticks, or 0 for a NULL or unused task.
 */
uint64_t task_get_cpu_time_ticks(TaskHandle_t xTask);

/**
 * @brief Stack-overflow hook called when task_check_stack_overflow() detects
 *        corruption in a task stack.
 *
 * The default implementation in tasks.c is weak, reports the task name
 * through panic_fatal(), and halts the CPU. Applications may override it.
 *
 * @param xTask Task whose stack overflowed.
 * @param pcTaskName Name of the offending task.
 */
void task_stack_overflow_hook(TaskHandle_t xTask, char *pcTaskName);

/**
 * @brief Enter a critical section by masking IRQs and incrementing nesting.
 */
void task_enter_critical(void);

/**
 * @brief Exit a critical section, unmasking IRQs when nesting reaches zero.
 */
void task_exit_critical(void);

#ifdef __cplusplus
}
#endif

#endif
