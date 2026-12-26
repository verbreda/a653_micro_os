<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

# TODO

Prioritized list of remaining bugs and suggested improvements for
`a653_micro_os`. Items are ordered from highest to lowest priority.

**Priority legend**

- **P0** — Reliability/correctness issue that can cause corruption, hangs, or memory faults when the affected feature is used.
- **P1** — Important correctness, portability, or testing gap.
- **P2** — Robustness, API completeness, or performance improvement.
- **P3** — Cleanup, documentation, or optional feature.

---

## P0 — Critical correctness

1. [x] **Avoid tick catch-up storms after long interrupt masking.**
   `timer_handler()` advances `CNTV_CVAL_EL0` by one period from the previous
   compare value. After a long critical section or IRQ-masked region, the
   next compare value can already be in the past, causing back-to-back timer
   interrupts until the timer catches up. Detect missed ticks and either
   account for them in one interrupt or clamp the next deadline relative to
   `CNTVCT_EL0`.

2. [x] **Make `sched_init()` safe against double initialization and creation order.**
   Calling `sched_init()` resets the ready/blocked queues and creates a
   second idle task without clearing existing TCB states or guarding against
   repeated initialization. Creating tasks before `sched_init()` also lets
   their ready entries be discarded. Add an initialized guard, clear task
   state once, and return an error if initialization is repeated or APIs are
   called out of order.

3. [x] **Validate scheduler API usage from invalid contexts.**
   Blocking/yielding inside critical sections, calling `task_enter_critical()` from
   an ISR, or calling task-only APIs before the scheduler starts can produce
   hangs or inconsistent state. Add assertions/guards for:
   - `task_enter_critical()` / `task_exit_critical()` called with interrupts already masked or from an ISR
   - `sched_sleep_until()` called with a non-zero critical nesting count
   - `sched_show()`/scheduler APIs before `sched_start()`

---

## P1 — Important correctness and portability

4. [ ] **Fix EL3/EL2 boot paths and explicit early interrupt masking.**
   The EL3→EL2 path is untested, and the direct-EL1 path assumes reset DAIF
   state. Explicitly mask DAIF at the very start of `_boot`, add a proper
   EL3 test configuration, and verify `SCR_EL3`/`HCR_EL2` settings on
   hardware or `-machine virt,secure=on`.

5. [ ] **Add interrupt-priority masking for critical sections.**
   `task_enter_critical()` disables all IRQs with `DAIF.I` instead of masking via
   the GIC priority mask register (`GICC_PMR`/`ICC_PMR_EL1`). This blocks
   high-priority interrupts and makes long critical sections degrade timer
   accuracy. Implement FreeRTOS-style priority masking and save/restore the
   priority mask per task.

6. [x] **Make task table capacity configurable and checked consistently.**
    The fixed `g_tasks[16]` array includes the idle task and silently rejects
    additional tasks via `task_create()` returning `NULL`. Define a
    `configMAX_TASKS` constant, document that one slot is reserved for idle,
    and make callers check the return value.

---

## P2 — Robustness and feature improvements

7. [ ] **Add a timeout/error path to UART polling.**
    `uart_putc()` loops forever waiting for the PL011 TX FIFO flag. Add a
    bounded retry/timeout and a diagnostic path for a stalled UART.

8. [x] **Add configurable time slicing and tick configuration.**
    Time slicing is hard-coded to every 100 ticks in `timer_handler()`.
    Expose `configUSE_TIME_SLICING`/`configTIME_SLICE_TICKS`, and make the
    relationship between tick rate and millisecond conversion explicit and
    validated at compile time.

9. [ ] **Make timer callback context restrictions explicit.**
    `timer_set_tick_callback()` callbacks run directly inside the timer IRQ handler.
    Document that callbacks must be ISR-safe, or provide a deferred-call
    mechanism/task notification for callbacks that need task context.

10. [ ] **Improve GIC initialization hygiene.**
    `gic_initialize()` in the GICv2 driver still performs some legacy setup
    (for example PPI target/configuration writes that may be read-only on real
    hardware) and clears pending state while the timer line can be asserted.
    Review both drivers for hardware compatibility beyond QEMU.

11. [ ] **Initialize and enable MMU/caches.**
    Boot currently disables the MMU and caches and never re-enables them.
    Build translation tables and enable instruction/data caches and MMU for
    realistic performance and memory permissions.

12. [ ] **Add ISR-safe scheduler APIs or make ISR restrictions explicit.**
    Only flag-based `sched_reschedule_request()` is currently safe from an ISR.
    Document ISR-safe operations and add ISR variants (e.g. wake/unblock
    from ISR) if future device drivers need them.

13. [ ] **Add synchronization and IPC primitives.**
    There are no queues, semaphores, mutexes, event groups, task
    notifications, or message buffers. Add at least a binary semaphore/mutex
    and a blocking queue; a mutex is also useful for UART/IPC synchronization.

14. [ ] **Add software timers and task notification support.**
    `timer_set_tick_callback()` is only a single global callback. Add a software
    timer service and per-task notification values similar to FreeRTOS.

---

## P3 — Cleanup and optional improvements

15. [ ] **Remove or use unused symbols identified by the audit.**
    Clean up unused code such as `g_currentTaskIdx`, `TCB_t::pPrev`,
    `portSP_ELx`, `portSTACK_GROWTH`, `portTICK_PERIOD_MS`, unused GIC
    macros/functions, `uart_puthex`, `aarch64_set_cntfrq_el0`, legacy CRT
    symbols/labels (`APU_PWRCTL`, `__libc_init_array` declarations, `.Lexit`),
    or add tests/uses for public APIs intended to remain.

16. [ ] **Remove dead legacy constants and labels from startup code.**
    `crt0.S` still contains legacy Xilinx/libc references and an unreachable
    `.Lexit` label; `boot.S` exports unused EL3/EL2 stack aliases. Trim them
    or document why they are retained.

17. [ ] **Reduce dead printf feature bloat.**
    `printf.c` includes floating-point/exponential formatting support even
    though the project only prints integers/strings. Consider disabling
    unused formatting features in `printf_config.h` or document how to enable
    them, and consider separate compilation excludes for unused API functions.

18. [ ] **Add coding-style and documentation automation.**
    Add a Doxygen configuration/target to generate API docs, run assembly
    syntax/lint checks, and ensure new code keeps prototypes documented with
    `/** ... */`.
