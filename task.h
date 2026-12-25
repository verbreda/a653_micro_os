
#ifndef INC_TASK_H
#define INC_TASK_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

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

#define configMAX_TASK_NAME_LEN 32

#ifndef configTICK_RATE_HZ
#define configTICK_RATE_HZ 1000
#endif

typedef uint64_t TickType_t;

typedef void (*TaskFunction_t)(void);

#define configSTACK_DEPTH_TYPE StackType_t
typedef uint64_t StackType_t;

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

typedef struct TCB_s
{
    volatile StackType_t *
        pxTopOfStack; /**< Points to the location of the last item placed on the tasks stack.  THIS MUST BE THE FIRST MEMBER OF THE TCB STRUCT. */
    StackType_t *pxStack; /**< Points to the start of the stack. */

    char pcTaskName[configMAX_TASK_NAME_LEN];

    struct TCB_s *pPrev;
    struct TCB_s *pNext;
    uint32_t priority;
    uint64_t wakeTimeMS;
    bool blocked;
} TCB_t, *TaskHandle_t;

/**
 * @brief Create a statically allocated task and add it to the ready queue.
 * @param name Human-readable task name (truncated to fit the TCB).
 * @param prio Task priority; higher numeric values run first.
 * @param pxTaskCode Entry point of the task function.
 * @param puxStackBuffer Caller-provided stack buffer (uint64_t words).
 * @param uxStackDepth Size of the stack buffer in StackType_t words.
 * @return Pointer to the new task's TCB, or NULL on invalid arguments or
 *         if the task table is full.
 */
TaskHandle_t TaskCreate(const char *name, uint32_t prio, TaskFunction_t pxTaskCode,
                        StackType_t *const puxStackBuffer,
                        const configSTACK_DEPTH_TYPE uxStackDepth);

/**
 * @brief Enter a critical section by masking IRQs and incrementing nesting.
 */
void EnterCritical(void);

/**
 * @brief Exit a critical section, unmasking IRQs when nesting reaches zero.
 */
void ExitCritical(void);

/**
 * @brief Select the next task to run and update the running task pointer.
 *
 * Called from the context-switch handler with interrupts masked.
 */
void RescheduleNow(void);

#ifdef __cplusplus
}
#endif

#endif
