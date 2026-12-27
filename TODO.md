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

## P2 — Robustness and feature improvements

1. [ ] **Add a timeout/error path to UART polling.**
   `uart_putc()` loops forever waiting for the PL011 TX FIFO flag. Add a
   bounded retry/timeout and a diagnostic path for a stalled UART.

2. [ ] **Make timer callback context restrictions explicit.**
   `timer_set_tick_callback()` callbacks run directly inside the timer IRQ handler.
   Document that callbacks must be ISR-safe, or provide a deferred-call
   mechanism/task notification for callbacks that need task context.

3. [ ] **Add ISR-safe scheduler APIs or make ISR restrictions explicit.**
   Only flag-based `sched_reschedule_request()` is currently safe from an ISR.
   Document ISR-safe operations and add ISR variants (e.g. wake/unblock
   from ISR) if future device drivers need them.

4. [ ] **Add synchronization and IPC primitives.**
   There are no queues, semaphores, mutexes, event groups, task
   notifications, or message buffers. Add at least a binary semaphore/mutex
   and a blocking queue; a mutex is also useful for UART/IPC synchronization.

5. [ ] **Add software timers and task notification support.**
   `timer_set_tick_callback()` is only a single global callback. Add a software
   timer service and per-task notification values similar to FreeRTOS.

---

## P3 — Cleanup and optional improvements

6. [ ] **Reduce dead printf feature bloat.**
   `printf.c` includes floating-point/exponential formatting support even
   though the project only prints integers/strings. Consider disabling
   unused formatting features in `printf_config.h` or document how to enable
   them, and consider separate compilation excludes for unused API functions.
