<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

# Public API and Lifecycle Reference

This document describes the public kernel APIs, internal interfaces shared
between kernel modules, and the runtime rules callers must follow. All
prototypes in the project headers include Doxygen-style documentation comments.

## Configuration (`include/config.h`)

| Macro | Default | Purpose |
| --- | --- | --- |
| `CONFIG_MAX_TASKS` | 16 | TCB slots including the idle task |
| `CONFIG_MAX_TASK_NAME_LEN` | 32 | Task name buffer size |
| `CONFIG_TICK_RATE_HZ` | 1000 | Scheduler tick rate |
| `CONFIG_MIN_STACK_WORDS` | 256 | Minimum task stack depth |
| `CONFIG_IDLE_STACK_WORDS` | 512 | Idle task stack depth |
| `CONFIG_DEFAULT_TASK_STACK_WORDS` | 1280 | Demo/application default stack |
| `CONFIG_TIME_SLICE_TICKS` | 1 | Ticks between time-slice reschedules |
| `CONFIG_ENABLE_ASSERTIONS` | 1 | Enable runtime lifecycle assertions |

## Startup and lifecycle rules

1. `platform_init()`
2. `sched_init()` — returns `0` on success, `-1` on duplicate init or idle
   task failure.
3. `task_create(...)` for application tasks.
4. `timer_start()`
5. `sched_start()` — does not return.

Additional rules:

- `task_create()` returns `NULL` before `sched_init()`, on invalid arguments,
  or when all `CONFIG_MAX_TASKS` slots are occupied.
- The caller owns task stack memory; the kernel stores the pointer only.
- `task_delete(NULL)` / `task_delete_self()` delete the running task and never
  return.
- `task_suspend(NULL)` suspends the running task; `task_resume()` re-queues a
  suspended task and may yield if it should preempt.
- The idle task cannot be deleted or suspended.
- `task_enter_critical()`/`task_exit_critical()` nest; blocking or yielding while
  `ullCriticalNesting` is non-zero triggers an assertion failure.
- `sched_lock()`/`sched_unlock()` may be nested; pass back the exact value
  returned by `sched_lock()`.

## Task API (`include/task.h`)

### `TaskHandle_t task_create(const char *name, uint32_t prio, TaskFunction_t pxTaskCode, void *pvParameters, StackType_t *const puxStackBuffer, const configSTACK_DEPTH_TYPE uxStackDepth)`

Create a statically allocated task and add it to the ready queue. The caller
owns the stack buffer, which is filled with `TASK_STACK_FILL_PATTERN` and
checked for overflow. Returns `NULL` before `sched_init()`, for invalid
arguments, or when no TCB slot is free.

### `void task_delete(TaskHandle_t xTask)`

Delete a task and free its TCB slot. Passing `NULL` deletes the current task
and never returns. The idle task cannot be deleted.

### `void task_delete_self(void)`

Delete the currently running task; equivalent to `task_delete(NULL)`. Never
returns.

### `void task_suspend(TaskHandle_t xTask)`

Suspend a task until resumed. Passing `NULL` suspends the current task and
switches away. The idle task cannot be suspended.

### `void task_resume(TaskHandle_t xTask)`

Re-queue a suspended task. Resuming a task with higher priority than the
running task requests a reschedule and may yield.

### `void task_set_priority(TaskHandle_t xTask, uint32_t prio)`

Change a task priority. Ready tasks are reinserted in priority order and a
reschedule is requested if needed.

### `void task_check_stack_overflow(TaskHandle_t xTask)`

Check a task's bottom-of-stack canary and saved stack pointer, invoking
`task_stack_overflow_hook()` if overwritten or out of bounds.

### `void task_uses_fpu(void)`

Mark the current task as using FP/SIMD registers so context switches preserve
`Q0-Q31`, `FPCR`, and `FPSR`.

### `size_t task_get_all(TaskHandle_t *pTasks, size_t maxTasks)`

Collect handles for all tasks currently occupying a TCB slot, skipping unused
slots, and return the number written.

### `uint64_t task_get_cpu_time_ticks(TaskHandle_t xTask)`

Return the cumulative CPU time a task has run for in timer ticks, including
elapsed time for the currently running task. Returns `0` for a NULL or unused
task.

### `void task_stack_overflow_hook(TaskHandle_t xTask, char *pcTaskName)`

Weak stack-overflow hook. The default implementation reports the task name
through `panic_fatal()` and halts.

### `void task_enter_critical(void)`

Raise the GIC CPU interrupt-priority mask (`CONFIG_GIC_CRITICAL_PRIORITY_MASK`)
and increment critical-section nesting, saving the previous per-task mask.
Asserts if called with IRQs already masked or from an interrupt handler.

### `void task_exit_critical(void)`

Decrement critical-section nesting and restore the saved priority mask when it
reaches zero. Asserts on underflow.

## Scheduler API (`include/sched.h`)

### `int sched_init(void)`

Initialize queues and create the idle task. Returns `0` on success and `-1` for
duplicate initialization or idle-task creation failure.

### `bool sched_is_initialized(void)`

Return true after `sched_init()` succeeds.

### `const char *sched_current_task_name(void)`

Return the current running task name, or `"(none)"` before the scheduler
starts.

### `void sched_start(void) __attribute__((noreturn))`

Select the highest-priority ready task and start it. Does not return.

### `void sched_reschedule_request(void)`

Set the pending-reschedule flag for the next scheduling point. Safe to call
from an ISR after initialization.

### `void sched_reschedule_now(void)`

Re-evaluate blocked wakeups and select the next task. Must be called with
interrupts masked from the context-switch path.

### `void sched_yield(void)`

Voluntarily yield the CPU using `svc #0`. Asserts if called before the
scheduler starts, from an ISR, or inside a critical section.

### `int sched_check_blocked_tasks(void)`

Move blocked tasks with `now >= wakeTimeTicks` to the ready queue and return
the number moved.

### `void sched_show(void)`

Print the running, ready, and blocked task lists to the console.

### `void sched_sleep_until_ticks(uint64_t wakeTimeTicks)`

Block the current task until the absolute tick deadline. Asserts if called
from an ISR, inside a critical section, or before initialization.

### `void sched_sleep_until(uint64_t wakeTimeMS)`

Convert an absolute millisecond deadline to ticks and call
`sched_sleep_until_ticks()`.

### `uint64_t sched_lock(void)`

Save the DAIF state, mask IRQs, and return the previous DAIF value for
`sched_unlock()`.

### `void sched_unlock(uint64_t state)`

Restore IRQ masking to the state captured by `sched_lock()`.

## Timer API (`include/timer.h`)

### `void timer_start(void)`

Start the architected virtual timer for `CONFIG_TICK_RATE_HZ`. Requires
`platform_init()` to have initialized the GIC and leaves CPU IRQs masked.

### `void timer_set_tick_callback(TickHandler_t callback)`

Register a callback invoked on every timer tick, or `NULL` to disable.
Callbacks execute in timer-IRQ context and must be ISR-safe.

### `void timer_sleep(uint32_t s)`

Block the current task for the requested number of seconds.

### `void timer_msleep(uint32_t ms)`

Block the current task for the requested number of milliseconds, rounding
sub-tick positive delays up to one tick.

### `void timer_handler(void)`

Handle a timer interrupt tick: clamp missed deadlines, update the tick count,
invoke the callback, check blocked tasks, request rescheduling, and program the
next compare value.

### `uint64_t timer_get_ticks(void)`

Return the elapsed tick count since timer startup.

### `uint64_t timer_get_time_ms(void)`

Return elapsed time in milliseconds derived from the tick count.

## Platform and diagnostics

### `void platform_init(void)` (`platform/qemu_virt/platform.h`)

Initialize board-specific hardware needed before kernel startup. For QEMU
`virt`, this calls `gic_initialize()`.

### `void panic_halt(void) __attribute__((noreturn))` (`kernel/panic.h`)

Stop execution permanently in a WFI loop.

### `void panic_fatal(const char *format, ...) __attribute__((noreturn, format(printf, 1, 2)))` (`kernel/panic.h`)

Mask interrupts, print a formatted diagnostic, and call `panic_halt()`.

### `KERNEL_ASSERT(condition, message)` (`kernel/panic.h`)

Macro that invokes `panic_fatal()` when `condition` is false and assertions are
enabled; otherwise expands to a no-op.

## Interrupt controller API (`drivers/gic.h`)

Selected at build time with `GIC_VERSION=2` or `GIC_VERSION=3`.

### `void gic_initialize(void)`

Initialize the configured distributor/redistributor, CPU interface, and timer
PPI.

### `int gic_find_pending_irq(irq_no *irqp)`

Acknowledge the next pending IRQ and write its ID to `*irqp`. Returns
`IRQ_FOUND` or `IRQ_NOT_FOUND` for a spurious interrupt.

### `void gic_eoi(irq_no irq)`

Signal end of interrupt for the acknowledged IRQ ID.

### `void gic_disable_int(irq_no irq)`

Disable the specified interrupt in the distributor or redistributor.

### `void gic_enable_int(irq_no irq)`

Enable the specified interrupt in the distributor or redistributor.

### `void gic_clear_pending(irq_no irq)`

Clear the pending state of the specified interrupt.

### `void gic_set_priority_mask(uint32_t mask)`

Set the CPU interface interrupt priority mask (GICv2 `GICC_PMR`, GICv3
`ICC_PMR_EL1`).

### `uint32_t gic_get_priority_mask(void)`

Return the current CPU interface interrupt priority mask.

## UART API (`drivers/uart.h`)

### `uint64_t uart_lock(void)`

Save DAIF state and disable IRQs for atomic console output.

### `void uart_unlock(uint64_t state)`

Restore IRQ masking saved by `uart_lock()`.

### `int _write(int file, const char *ptr, int len)`

Write bytes for stdout/stderr descriptors and return `len`.

### `void _putchar(char c)`

Output a single character for the printf backend.

### `void uart_putc(const char c)`

Transmit one character on UART0, waiting for FIFO readiness.

### `bool uart_try_getc(char *c)`

Read a character from UART0 if the receive FIFO is not empty. Returns `true`
when a character was stored in `*c`, or `false` when no input is available.

### `void uart_puts(const char *s)`

Transmit a null-terminated string.

## Exception handlers (`arch/aarch64/exception.h`)

### `void exception_irq(void)`

Acknowledge and dispatch a pending IRQ, then complete it with EOI.

### `void exception_fiq(void)`

Fatal FIQ handler; reports exception registers through `panic_fatal()`.

### `void exception_synchronous(void)`

Fatal synchronous exception handler; reports exception registers through
`panic_fatal()`.

### `void exception_serror(void)`

Fatal SError handler; reports exception registers through `panic_fatal()`.

## AArch64 register accessors (`arch/aarch64/aarch64.h`)

- `uint32_t aarch64_get_cntv_ctl(void)` — read `CNTV_CTL_EL0`.
- `void aarch64_disable_cntv(void)` — disable the virtual timer.
- `void aarch64_enable_cntv(void)` — enable the virtual timer.
- `uint32_t aarch64_get_cntfrq_el0(void)` — read the counter frequency.
- `uint64_t aarch64_get_cntvct_el0(void)` — read the virtual counter value.
- `uint64_t aarch64_get_cntv_cval_el0(void)` — read the timer compare value.
- `void aarch64_set_cntv_cval_el0(uint64_t cntv_cval_el0)` — write the timer compare value.
- `uint64_t aarch64_get_esr_el1(void)` — read the exception syndrome register.
- `uint64_t aarch64_get_elr_el1(void)` — read the exception link register.
- `uint64_t aarch64_get_far_el1(void)` — read the fault address register.
- `uint64_t aarch64_get_spsr_el1(void)` — read the saved program status register.

## Formatted output (`lib/printf/printf.h`)

- `void _putchar(char character)` — output backend hook.
- `int printf_(const char *format, ...)` — formatted console output.
- `int sprintf_(char *buffer, const char *format, ...)` — unbounded formatted string write.
- `int snprintf_(char *buffer, size_t count, const char *format, ...)` — bounded formatted string write.
- `int vsnprintf_(char *buffer, size_t count, const char *format, va_list va)` — bounded formatted write with a `va_list`.
- `int vprintf_(const char *format, va_list va)` — formatted console output with a `va_list`.
- `int fctprintf(void (*out)(char character, void *arg), void *arg, const char *format, ...)` — formatted output through a callback.

## Internal kernel interfaces

These headers are internal to the kernel modules but documented because they
form the contract between `sched.c`, `tasks.c`, and assembly.

### `kernel/sched_internal.h`

- `bool sched_add_task(struct TCB_s *pTask)` — add a task to the ready queue
  and return true if it preempts the running task.
- `bool sched_priority_changed(struct TCB_s *pTask)` — reorder a ready task
  after a priority change and return true if preemption is required.
- `void sched_remove_task(struct TCB_s *pTask)` — remove a task from the
  ready and blocked queues.
- `bool sched_is_idle_task(TaskHandle_t xTask)` — test whether a handle is the
  idle task.

### `kernel/task_queue.h`

- `void task_queue_init(TCBQueue_t *pQueue)` — initialize an empty queue.
- `void task_queue_add(TCBQueue_t *pQueue, struct TCB_s *pTask)` — insert a task
  by descending priority with FIFO ordering for equal priorities.
- `void task_queue_remove(TCBQueue_t *pQueue, struct TCB_s *pTask)` — remove a
  task from the queue if present.
- `struct TCB_s *task_queue_pop_head(TCBQueue_t *pQueue)` — remove and return the
  highest-priority task, or `NULL` if empty.

### `kernel/port.h`

- `void port_start_first_task(void) __attribute__((noreturn))` — restore the selected
  task context and enter it; implemented in `arch/aarch64/portASM.S`.
- Extern assembly-shared symbols: `ullPortYieldRequired`,
  `ullPortInterruptNesting`, `ullCriticalNesting`,
  `ullPortTaskHasFPUContext`, and `g_pRunningTask`.
