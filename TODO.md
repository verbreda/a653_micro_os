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

1. [ ] **Protect scheduler queues from concurrent modification.**
   `TaskCreate()`/`SchedulerAddTask()` can modify `g_readyQueue` from task
   context while the timer IRQ path calls `SchedCheckBlockedTasks()` and
   `RescheduleNow()`. No critical section guards these mutations. Wrap all
   scheduler/task-queue modifications in a scheduler lock (or mask IRQs), and
   document which APIs are callable from tasks versus ISRs.

2. [ ] **Prevent tasks from returning into address zero.**
   A task function that returns executes `RET` with its initial `X30 == 0`,
   jumping to address `0x0` and faulting. Add a trampoline/exit handler that
   traps, reports the task name, and optionally deletes the task or halts.

3. [ ] **Remove the undefined macro reference in `gic_v3.h`.**
   `REG_GIC_GICD_TYPE` expands to `GIC_GICD_TYPE`, but the register macro is
   named `GIC_GICD_TYPER`. Any future use of `REG_GIC_GICD_TYPE` will fail
   to compile. Fix the typo or remove the unused macro.

4. [ ] **Avoid tick catch-up storms after long interrupt masking.**
   `timer_handler()` advances `CNTV_CVAL_EL0` by one period from the previous
   compare value. After a long critical section or IRQ-masked region, the
   next compare value can already be in the past, causing back-to-back timer
   interrupts until the timer catches up. Detect missed ticks and either
   account for them in one interrupt or clamp the next deadline relative to
   `CNTVCT_EL0`.

5. [ ] **Make `SchedulerInit()` safe against double initialization and creation order.**
   Calling `SchedulerInit()` resets the ready/blocked queues and creates a
   second idle task without clearing `g_taskCount` or existing TCBs. Creating
   tasks before `SchedulerInit()` also lets their ready entries be discarded.
   Add an initialized guard, clear task state once, and return an error if
   initialization is repeated or APIs are called out of order.

6. [ ] **Validate scheduler API usage from invalid contexts.**
   Blocking/yielding inside critical sections, calling `EnterCritical()` from
   an ISR, or calling task-only APIs before the scheduler starts can produce
   hangs or inconsistent state. Add assertions/guards for:
   - `EnterCritical()` / `ExitCritical()` called with interrupts already masked or from an ISR
   - `SchedSleepUntil()` called with a non-zero critical nesting count
   - `SchedShow()`/scheduler APIs before `SchedulerStart()`

---

## P1 — Important correctness and portability

7. [ ] **Fix EL3/EL2 boot paths and explicit early interrupt masking.**
   The EL3→EL2 path is untested, and the direct-EL1 path assumes reset DAIF
   state. Explicitly mask DAIF at the very start of `_boot`, add a proper
   EL3 test configuration, and verify `SCR_EL3`/`HCR_EL2` settings on
   hardware or `-machine virt,secure=on`.

8. [ ] **Add real GICv3 support or rename the driver.**
   `gic_v3.c` currently implements the GICv2 MMIO layout (GICD at
   `0x08000000`, GICC at `0x08010000`) and will not work on GICv3
   redistributor/ICC system-register configurations. Either rename the
   driver to `gic_v2` and document the restriction, or implement GICv3
   redistributor and `ICC_*` system-register support.

9. [ ] **Add interrupt-priority masking for critical sections.**
   `EnterCritical()` disables all IRQs with `DAIF.I` instead of masking via
   the GIC priority mask register (`GICC_PMR`/`ICC_PMR_EL1`). This blocks
   high-priority interrupts and makes long critical sections degrade timer
   accuracy. Implement FreeRTOS-style priority masking and save/restore the
   priority mask per task.

10. [ ] **Add task parameters and task lifecycle APIs.**
    `TaskFunction_t` is `void (*)(void)`, so tasks cannot receive arguments.
    Extend it to `void (*)(void *)`, pass the argument in `X0` in the initial
    context frame, and add APIs for task deletion, self-deletion, suspend,
    resume, and priority changes.

11. [ ] **Add header dependency tracking to the Makefile.**
    The current Makefile does not generate `.d` dependency files (`-MMD -MP`),
    so editing a header such as `task.h` may not rebuild dependent objects.
    Add dependency generation and include the generated files.

12. [ ] **Add automated QEMU tests and CI.**
    There is no regression test for context switching, priorities, sleep
    wakeups, timer ticks, critical nesting, or interrupt handling. Add a
    scripted QEMU test target that checks expected output/timeouts, plus CI
    running a clean build and smoke test.

13. [ ] **Add task stack overflow detection.**
    There is no stack canary/watermark or overflow hook. Add a stack fill
    pattern, a hook invoked before switching, and a diagnostic that prints
    the offending task name.

14. [ ] **Make task table capacity configurable and checked consistently.**
    The fixed `g_tasks[16]` array includes the idle task and silently rejects
    additional tasks via `TaskCreate()` returning `NULL`. Define a
    `configMAX_TASKS` constant, document that one slot is reserved for idle,
    and make callers check the return value.

---

## P2 — Robustness and feature improvements

15. [ ] **Make console output atomic across tasks.**
    `printf`/`uart_puts` are unprotected at the UART level. Callers currently
    use `EnterCritical()` around individual prints, which disables interrupts
    for the whole UART transfer. Add a UART mutex/semaphore or a short
    interrupt-safe output lock and remove long critical sections around I/O.

16. [ ] **Add a timeout/error path to UART polling.**
    `uart_putc()` loops forever waiting for the PL011 TX FIFO flag. Add a
    bounded retry/timeout and a diagnostic path for a stalled UART.

17. [ ] **Reduce FP/SIMD save/restore overhead.**
    Every context switch saves/restores all 32 Q registers plus FPCR/FPSR
    unconditionally. Add lazy/optional FPU context support (for example, save
    only after a task first uses FP/SIMD, as FreeRTOS does).

18. [ ] **Add configurable time slicing and tick configuration.**
    Time slicing is hard-coded to every 100 ticks in `timer_handler()`.
    Expose `configUSE_TIME_SLICING`/`configTIME_SLICE_TICKS`, and make the
    relationship between tick rate and millisecond conversion explicit and
    validated at compile time.

19. [ ] **Make timer callback context restrictions explicit.**
    `TickSetCallback()` callbacks run directly inside the timer IRQ handler.
    Document that callbacks must be ISR-safe, or provide a deferred-call
    mechanism/task notification for callbacks that need task context.

20. [ ] **Improve GIC initialization hygiene.**
    `gic_v3_initialize()` writes PPI target/configuration registers that may
    be read-only on real GIC implementations, clears pending state while the
    timer line can be asserted, and does not explicitly configure interrupt
    groups. Clean up GICv2-specific setup and add register-access comments for
    hardware compatibility.

21. [ ] **Initialize and enable MMU/caches.**
    Boot currently disables the MMU and caches and never re-enables them.
    Build translation tables and enable instruction/data caches and MMU for
    realistic performance and memory permissions.

22. [ ] **Add ISR-safe scheduler APIs or make ISR restrictions explicit.**
    Only flag-based `RescheduleRequest()` is currently safe from an ISR.
    Document ISR-safe operations and add ISR variants (e.g. wake/unblock
    from ISR) if future device drivers need them.

23. [ ] **Add synchronization and IPC primitives.**
    There are no queues, semaphores, mutexes, event groups, task
    notifications, or message buffers. Add at least a binary semaphore/mutex
    and a blocking queue; a mutex is also useful for UART/IPC synchronization.

24. [ ] **Add software timers and task notification support.**
    `TickSetCallback()` is only a single global callback. Add a software
    timer service and per-task notification values similar to FreeRTOS.

---

## P3 — Cleanup and optional improvements

25. [ ] **Remove or use unused symbols identified by the audit.**
    Clean up unused code such as `g_currentTaskIdx`, `TCB_t::pPrev`,
    `portSP_ELx`, `portSTACK_GROWTH`, `portTICK_PERIOD_MS`, unused GIC
    macros/functions, `uart_puthex`, `raw_write_cntfrq_el0`, legacy CRT
    symbols/labels (`APU_PWRCTL`, `__libc_init_array` declarations, `.Lexit`),
    or add tests/uses for public APIs intended to remain.

26. [ ] **Remove dead legacy constants and labels from startup code.**
    `crt0.S` still contains legacy Xilinx/libc references and an unreachable
    `.Lexit` label; `boot.S` exports unused EL3/EL2 stack aliases. Trim them
    or document why they are retained.

27. [ ] **Make the QEMU run/debug targets explicit about GIC version.**
    Use `-machine virt,gic-version=2` in `make run`/`make debug` so the
    behavior matches the current GICv2-only driver across QEMU versions.

28. [ ] **Reduce dead printf feature bloat.**
    `printf.c` includes floating-point/exponential formatting support even
    though the project only prints integers/strings. Consider disabling
    unused formatting features in `printf_config.h` or document how to enable
    them, and consider separate compilation excludes for unused API functions.

29. [ ] **Add linker-script safeguards for stacks and heap.**
    Reserve guard regions or explicit sizes for task stacks/exception stacks,
    verify `_EL1_STACK_SIZE`/`_EL0_STACK_SIZE` against actual worst-case
    handler/task usage, and remove the currently unused `.heap` reservation
    or document its future purpose.

30. [ ] **Add coding-style and documentation automation.**
    Add a Doxygen configuration/target to generate API docs, run assembly
    syntax/lint checks, and ensure new code keeps prototypes documented with
    `/** ... */`.
