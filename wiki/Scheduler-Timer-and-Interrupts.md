<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

# Scheduler, Timer and Interrupts

## Scheduler overview

Scheduler state moves through `UNINITIALIZED -> INITIALIZED -> RUNNING`.
Initialization is guarded so duplicate `sched_init()` calls return `-1`.
Tasks may only be created after initialization.

Ready tasks are stored in a priority-ordered singly linked queue
(`kernel/task_queue.c`):

- higher numeric priority runs first
- equal priorities are FIFO
- blocked tasks wait in a separate queue using absolute tick deadlines
- suspended tasks are kept off both queues

`sched_add_task()`, `sched_priority_changed()`, and
`sched_remove_task()` form the internal task/scheduler interface declared in
`kernel/sched_internal.h`.

## Task lifecycle

`kernel/tasks.c` owns:

- the static TCB table (`g_tasks[CONFIG_MAX_TASKS]`)
- `task_create()` and initial 102-word context-frame construction
- `task_delete()`, `task_delete_self()`, `task_suspend()`, `task_resume()`, and
  `task_set_priority()`
- stack canary/overflow checking
- FP/SIMD opt-in (`task_uses_fpu()`)
- per-task critical-section nesting and saved GIC priority mask
  (`task_enter_critical()`/`task_exit_critical()`)

The idle task cannot be deleted or suspended. A task returning from its entry
function enters a panic trap rather than returning to address zero.

## Locking and assertions

`sched_lock()` saves DAIF and masks IRQs; `sched_unlock()` restores the saved
state. Locking is nestable. When `CONFIG_ENABLE_ASSERTIONS` is enabled, the
kernel checks:

- task creation before initialization
- scheduler start in the wrong state
- yielding before start, from an IRQ, or inside a critical section
- sleeping from an IRQ or inside a critical section
- `task_enter_critical()` with IRQs already masked or from an ISR
- `task_exit_critical()` without matching `task_enter_critical()`

Assertion failures go through `panic_fatal()`, which masks interrupts, prints a
message, and halts.

## Timer behavior

`platform_init()` initializes the GIC separately from `timer_start()`.
`timer_start()`:

1. reads `CNTFRQ_EL0`
2. computes the reload period for `CONFIG_TICK_RATE_HZ`
3. programs `CNTV_CVAL_EL0`
4. enables the virtual timer

`timer_handler()` runs in timer-IRQ context:

- computes the next compare value relative to the previous deadline
- detects late interrupts and clamps the next deadline to `now + period`,
  accounting for missed ticks to avoid interrupt storms
- increments the tick counter
- invokes the optional tick callback
- wakes expired blocked tasks
- requests a reschedule every `CONFIG_TIME_SLICE_TICKS` ticks or when a task
  wakes

`timer_set_tick_callback()` callbacks run directly in ISR context and must be ISR-safe.

## Interrupts and exceptions

- Task context uses EL1t (`SP_EL0`); handlers use EL1h (`SP_EL1`).
- IRQ entry saves volatile state, ELR, and SPSR, then calls
  `exception_irq()` in `arch/aarch64/exception.c`.
- `exception_irq()` acknowledges through the selected GIC driver, dispatches
  IRQ 27 to `timer_handler()`, and sends EOI.
- The outer IRQ handler performs context switching when
  `ullPortYieldRequired` is set and `sched_reschedule_now()` selects the next task.
- FIQ, synchronous faults, and SError report `ESR_EL1`, `ELR_EL1`, `FAR_EL1`,
  `SPSR_EL1`, and the current task name through `panic_fatal()`.

## GIC drivers

The build selects one implementation via `GIC_VERSION`:

- **GICv2** (`drivers/gic_v2.c`): MMIO distributor at `0x08000000`, CPU
  interface at `0x08010000`, IAR/EOIR acknowledgement.
- **GICv3** (`drivers/gic_v3.c`): distributor at `0x08000000`, redistributor at
  `0x080A0000`, ICC system registers (`ICC_IAR1_EL1`/`ICC_EOIR1_EL1`), Group 1
  non-secure interrupts, affinity routing enabled.

## UART and console

`drivers/uart.c` drives the QEMU PL011 UART at `0x09000000` with polling.
UART addresses are defined in `platform/qemu_virt/board.h`. Console locking
uses `uart_lock()`/`uart_unlock()` to mask IRQs during atomic output.
