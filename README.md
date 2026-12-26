# a653_micro_os

A small bare-metal AArch64 RTOS/scheduler for QEMU's `virt` machine and the
Cortex-A53 CPU. It implements a static, priority-based preemptive scheduler,
an AArch64 context-switch port, configurable GICv2/GICv3 interrupt controller
drivers, an architected virtual-timer tick, and a simple PL011 UART console.

The code is intentionally compact and self-contained: it builds with a
cross-GCC toolchain and no host operating system or standard library, and it
runs directly from QEMU `-kernel`.

---

## Features

- AArch64 boot from EL3/EL2/EL1 down to EL1, single-core bring-up
- Static task control blocks and task stacks (up to 16 slots, reusable after deletion)
- Priority-based preemptive scheduling; higher numeric priority runs first
- Ready, blocked, and suspended task states with sleep support
- Task parameters, deletion, self-deletion, suspend, resume, and priority changes
- Per-task stack fill pattern/canary with overflow detection and hook
- EL1t tasks with separate EL1h handler stack
- Full GPR context save/restore plus ELR/SPSR, per-task critical-section
  nesting, and opt-in lazy FP/SIMD (`Q0-Q31`, `FPCR`, `FPSR`) context saving
- Scheduler queue locking around task and ISR-visible state changes
- Per-task critical sections (`EnterCritical` / `ExitCritical`)
- ARM architected virtual timer (`CNTV`) tick
- Build-time selectable GICv2 and GICv3 drivers with IAR acknowledgement and
  EOIR completion; GICv3 uses redistributors and ICC system registers
- IRQ nesting counter and atomic UART console output locking
- PL011 UART polling output and small `printf` implementation
- Static-link bare-metal Makefile build with header dependency tracking
- Automated ELF/QEMU tests for both GIC implementations and GitHub CI/release
  workflows

---

## Source Layout

See `docs/architecture.md`, `docs/porting.md`, and `docs/api.md` for the
architectural overview, porting contract, and API lifecycle rules. The same
material is mirrored under `wiki/` for publication to the GitHub Wiki.

| Path | Purpose |
| --- | --- |
| `app/main.c` | Demo application startup sequence and three periodic tasks |
| `platform/qemu_virt/board.h` | QEMU `virt` MMIO bases and interrupt IDs |
| `platform/qemu_virt/platform.c` | Board initialization (`platform_init`) |
| `arch/aarch64/boot.S` | Reset entry, EL3/EL2/EL1 bring-up, stacks, vectors setup |
| `arch/aarch64/crt0.S` | Zero `.sbss`/`.bss`, call `main()`, halt if it returns |
| `arch/aarch64/asm_vectors.S` | AArch64 exception vector table |
| `arch/aarch64/portASM.S` | Context save/restore, SWI/SVC yield, IRQ switch path |
| `arch/aarch64/exception.c` / `.h` | IRQ dispatch and fatal exception diagnostics |
| `arch/aarch64/aarch64.c` / `.h` | AArch64 system-register accessors |
| `drivers/gic.h` | Common GIC API and GICv2/GICv3 build-time selection |
| `drivers/gic_v2.c` / `.h` | GICv2 distributor/CPU-interface driver |
| `drivers/gic_v3.c` / `.h` | GICv3 distributor/redistributor/ICC driver |
| `drivers/uart.c` / `.h` | PL011 UART output functions and console lock |
| `kernel/tasks.c` | TCB table, task lifecycle, stack frames, critical sections |
| `kernel/sched.c` | Scheduler state, queues, selection, yield/sleep handling |
| `kernel/task_queue.c` / `.h` | Priority-ordered task queue used by scheduler/tests |
| `kernel/timer.c` | Virtual timer setup, tick handler, time and sleep helpers |
| `kernel/panic.c` / `.h` | Central panic/halt handling and assertions |
| `kernel/port.h` | Symbols shared between C and `portASM.S` |
| `kernel/sched_internal.h` | Internal task/scheduler queue interface |
| `include/config.h` | Central compile-time kernel configuration |
| `include/task.h` | Task types, TCB definition, lifecycle/critical prototypes |
| `include/sched.h` | Scheduler public API |
| `include/timer.h` | Timer and sleep API |
| `lib/printf/` | Freestanding printf/sprintf/snprintf implementation |
| `docs/` | Architecture, porting, and API documentation |
| `wiki/` | GitHub Wiki page sources (Home, API, architecture, porting, build, CI) |
| `tests/` | ELF, QEMU smoke, and host queue unit tests |
| `linker.ld` | RAM layout, sections, stacks, entry point |
| `Makefile` | Cross-build, QEMU run/debug, test, format, and lint targets |

## Memory Map and Linker Layout

The linker script places the image in RAM starting at `0x40000000`:

| Region | Location | Notes |
| --- | --- | --- |
| `.boot` / `.text` / `.vectors` | `0x40000000` | Entry is `_boot`; vector table is 2 KiB aligned |
| `.rodata`, `.data`, `.bss` | Follows text | `.bss` and `.sbss` are zeroed by `crt0.S` |
| `.stack` | Follows bss | EL3/EL2/EL1/EL0 stacks with reserved guard bands below each stack; EL1 and EL0 default to 16 KiB each |
| `_end` | End of image | |

The image is linked statically (`-nostdlib -static -nostartfiles`) with entry
point `_boot`.

---

## Boot Flow

1. QEMU starts execution at `_boot` in `arch/aarch64/boot.S`.
2. Only core 0 continues; secondary cores loop on `wfi`.
3. The code inspects `CurrentEL`:
   - EL3: sets `SCR_EL3.NS`/`RW`, enters EL2, then continues.
   - EL2: sets `HCR_EL2.RW`, `CPTR_EL2`, `CNTHCTL_EL2`, and `CNTVOFF_EL2`,
     then enters EL1h with interrupts masked.
   - EL1: continues directly to `InitEL1`.
4. `InitEL1` installs the vector table (`VBAR_EL1`), enables FP/SIMD access
   (`CPACR_EL1`), sets up `SP_EL1` (handler/main stack) and `SP_EL0`
   (initial task stack), disables the MMU, and invalidates caches.
5. Execution transfers to `_startup` in `crt0.S`, which clears `.sbss` and
   `.bss`, then calls `main()`.
6. `main()` calls `platform_init()`, initializes the scheduler (including the
   idle task), creates the demo tasks, prints the initial scheduler state,
   starts the timer, and calls `SchedulerStart()`.
7. `SchedulerStart()` selects the highest-priority ready task and calls
   `StartFirstTask()`, whose `ERET` enters the first task in EL1t with
   interrupts unmasked.

CPU interrupts remain masked during boot and scheduler setup; the first task's
saved `SPSR` enables them on exception return.

---

## Exception and Interrupt Handling

The vector table in `arch/aarch64/asm_vectors.S` has 16 entries (2 KiB total), covering:

- Current EL with SP0 (EL1t tasks)
- Current EL with SPx (EL1h handler stack)
- Lower EL AArch64
- Lower EL AArch32

Synchronous exceptions from task context go to `SWIInterruptHandler`, which
handles `SVC #0` yields. IRQ entries go to `IRQInterruptHandler`:

1. Volatile registers, `ELR_EL1`, and `SPSR_EL1` are saved on the EL1 handler
   stack (`SP_EL1`).
2. `ullPortInterruptNesting` is incremented.
3. `IRQInterrupt()` in `arch/aarch64/exception.c` acknowledges the interrupt by reading
   `GICC_IAR`, dispatches the timer IRQ if applicable, and writes `GICC_EOIR`.
4. If this was not a nested interrupt and `ullPortYieldRequired` is set, the
   handler restores the interrupted task state, performs a full context save,
   calls `RescheduleNow()`, and restores the next task.
5. Otherwise it restores the interrupted context and returns with `ERET`.

Nested interrupts do not trigger a context switch; only the outermost IRQ
handles pending reschedules. FIQ, synchronous faults outside SVC handling, and
SError enter the panic path, dumping `ESR_EL1`, `ELR_EL1`, `FAR_EL1`,
`SPSR_EL1`, and the current task name before halting.

---

## Context Switching and Stacks

- Tasks run in EL1t using `SP_EL0`.
- Exception handlers and kernel/startup code run in EL1h using `SP_EL1`.
- `SWIInterruptHandler` and the IRQ switch path save a full task frame on the
  task's `SP_EL0` stack.
- A task frame contains:
  - `X0-X30` and a zero pad word
  - `ELR_EL1` and `SPSR_EL1`
  - Critical-section nesting count (with a pad word)
  - `FPCR` and `FPSR`
  - `Q0-Q31` FP/SIMD registers
- `RESTORE_CONTEXT` restores the frame, switches back to the handler stack,
  and executes `ERET`.
- `ullCriticalNesting` is a per-task value saved and restored with the
  context.

---

## Scheduler

Task queues are implemented by `kernel/task_queue.c` as priority-ordered singly
linked lists (`TCBQueue_t`). `kernel/sched.c` keeps:

- `g_readyQueue` — runnable tasks, sorted by descending priority (FIFO among
  equal priorities)
- `g_blockedQueue` — sleeping tasks waiting for `wakeTimeTicks`

Task state is tracked in `TCB_t::state` (`READY`, `RUNNING`, `BLOCKED`,
`SUSPENDED`, or `UNUSED` for a free TCB slot). Scheduler queue mutations are
protected by `SchedLock()`/`SchedUnlock()`, which save and restore the DAIF
IRQ-mask state and can be nested. Internal queue helpers used by task lifecycle
code are declared in `kernel/sched_internal.h`.

Configuration constants such as task-table size, tick rate, idle stack depth,
and time-slice interval are centralized in `include/config.h`.

Key behavior:

- Higher numeric priority values run first.
- `SchedulerInit()` returns `0` on success and `-1` on duplicate
  initialization; it creates `IdleTask` at priority 0.
- `TaskCreate()` allocates a free TCB from the static
  `g_tasks[CONFIG_MAX_TASKS]` table (only after scheduler initialization),
  fills the caller-provided stack with `TASK_STACK_FILL_PATTERN`, and
  initializes a 102-word context frame. `pvParameters` is passed in `X0`.
- `SchedulerStart()` requires an initialized scheduler, pops the
  highest-priority ready task, and starts it.
- `RescheduleNow()` checks blocked-task wakeups, re-queues the running task
  unless it is blocked, suspended, or deleted, checks stack canaries, and
  selects the highest-priority ready task.
- `SchedYield()` executes `svc #0` for an immediate voluntary switch.
- `SchedSleepUntilTicks()` / `SchedSleepUntil()` mark the current task blocked
  with an absolute tick deadline and yield. Blocking inside a critical section
  or interrupt handler triggers an assertion failure.
- `SchedCheckBlockedTasks()` moves tasks with `now >= wakeTimeTicks` back to
  the ready queue and returns how many tasks were moved.
- `timer_handler()` requests a reschedule every `CONFIG_TIME_SLICE_TICKS`
  ticks or whenever a blocked task becomes due.
- `TaskCreate()`, `TaskDelete()`/`TaskDeleteSelf()`, `TaskSuspend()`,
  `TaskResume()`, and `TaskSetPriority()` live in `kernel/tasks.c`. The idle
  task cannot be deleted or suspended.
- `TaskCheckStackOverflow()` checks the bottom-of-stack canary and saved stack
  pointer; failures invoke `vApplicationStackOverflowHook()` (weak default
  panics and halts).
- `SchedShow()` prints the current running, ready, and blocked tasks.

A task that returns from its entry function branches to an internal exit trap
that panics with the task name instead of returning to address zero. Task
entry points should still loop forever.

FP/SIMD context is saved lazily: `ullPortTaskHasFPUContext` starts at zero for
each task, and a task must call `TaskUsesFPU()` (or
`portTASK_USES_FLOATING_POINT()`) before executing FP/SIMD instructions. Context
switches skip the 0x210-byte FPU frame area for tasks that never opt in.

## Timer and Timekeeping

`kernel/timer.c` uses the ARM architected virtual timer:

- `platform_init()` initializes the GIC; `TimerStart()` reads `CNTFRQ_EL0`,
  computes the reload period for `configTICK_RATE_HZ` (default 1000 Hz from
  `include/config.h`), programs `CNTV_CVAL_EL0`, and enables the virtual timer.
  It leaves CPU IRQs masked.
- `timer_handler()` runs from the timer IRQ and:
  - clamps the next compare value relative to `CNTVCT_EL0` when interrupts were
    masked past one or more deadlines, accounting for missed ticks instead of
    causing an interrupt storm,
  - increments the 64-bit tick counter,
  - calls the registered tick callback if set,
  - checks blocked-task wakeups,
  - requests rescheduling every `CONFIG_TIME_SLICE_TICKS` ticks or when a task
    wakes.
- `GetTicks()` returns the tick count since startup.
- `GetTimeMS()` converts ticks to elapsed milliseconds.
- `sleep(seconds)` and `msleep(milliseconds)` block the current task via
  `SchedSleepUntilTicks()`.

The timer PPI is IRQ 27 on QEMU `virt`, configured level-sensitive with a low
priority (`0xF0`) and priority mask `0xFF`.

## Interrupt Controller

The GIC implementation is selected at build time with `GIC_VERSION=2` (default)
or `GIC_VERSION=3`. The common interface is declared in `gic.h`; the selected
source (`gic_v2.c` or `gic_v3.c`) implements the same API.

### GICv2 (`GIC_VERSION=2`)

`drivers/gic_v2.c` uses the GICv2 MMIO register layout on QEMU `virt`:

- Distributor base: `0x08000000`
- CPU interface base: `0x08010000`
- Timer PPI: IRQ 27 (`TIMER_IRQ` in `board.h`)

It disables the controller, clears pending/enable state, sets priorities,
targets SPIs to CPU 0, configures the timer PPI level-sensitive, and enables
the distributor and CPU interface. Interrupt acknowledgement reads `GICC_IAR`;
completion writes `GICC_EOIR`.

### GICv3 (`GIC_VERSION=3`)

`drivers/gic_v3.c` uses the GICv3 QEMU `virt` layout:

- Distributor base: `0x08000000`
- Redistributor base: `0x080A0000` (stride `0x20000`, CPU0 frame)
- Timer PPI: IRQ 27 in the redistributor SGI/PPI frame

It enables distributor affinity routing (`GICD_CTLR.ARE_NS`) and Group 1
non-secure interrupts, wakes the CPU0 redistributor via `GICR_WAKER`,
configures the redistributor PPI priority/group/configuration/enable registers,
and initializes the CPU interface through `ICC_SRE_EL1`, `ICC_PMR_EL1`,
`ICC_BPR1_EL1`, and `ICC_IGRPEN1_EL1`. Acknowledgement reads `ICC_IAR1_EL1`
and completion writes `ICC_EOIR1_EL1`.

`IRQInterrupt()` in `arch/aarch64/exception.c` dispatches IRQ 27 to `timer_handler()`.

---

## UART and Console Output

`drivers/uart.c` drives the QEMU PL011 UART at `0x09000000` using polling:

- `uart_putc()` waits for the transmit FIFO flag at offset `0x18`, then writes
  the character data register.
- `uart_puts()` writes a null-terminated string.
- `uart_puthex()` prints a 64-bit value in hexadecimal.
- `_putchar()` connects the tiny `printf` implementation to the UART.
- `_write()` provides a stdout/stderr-style byte writer.

`lib/printf/printf.c` implements `printf_`, `sprintf_`, `snprintf_`, `vsnprintf_`,
`vprintf_`, and `fctprintf`; `lib/printf/printf.h` maps standard names to the underscore
variants.

---

## Building and Running

Requirements:

- `aarch64-linux-gnu-gcc` cross toolchain
- `make`
- `qemu-system-aarch64`
- `clang-format` / `cppcheck` for optional lint targets

Build (default GICv2):

```sh
make
```

Build for GICv3:

```sh
make clean
make GIC_VERSION=3
```

This produces `build/kernel.elf` (statically linked) and `build/kernel.list`
(disassembly).

Run in QEMU:

```sh
make run
```

Equivalent QEMU command for the default GICv2 build:

```sh
qemu-system-aarch64 -machine virt,gic-version=2 -cpu cortex-a53 -m 1G \
  -serial stdio -nographic -nodefaults -kernel build/kernel.elf
```

For a GICv3 build, use `-machine virt,gic-version=3`.

Debug with GDB:

```sh
make debug
# In another terminal:
make connect_debug
```

Clean:

```sh
make clean
```

Test:

```sh
make test
```

`make test` runs the host-side task-queue unit test, builds and tests both GIC
configurations (`build/gic2/kernel.elf` and `build/gic3/kernel.elf`), checks
each ELF structure (static link, entry point, required symbols, 2 KiB-aligned
vector table), and runs a QEMU smoke test for GICv2 (`virt,gic-version=2`) and
GICv3 (`virt,gic-version=3`) that verifies scheduler priority order and
periodic task wakeups.

Formatting and static analysis:

```sh
make format        # apply clang-format to source and headers
make format-check  # verify formatting without modifying files
make cppcheck      # run cppcheck static analysis
make lint          # format-check + cppcheck
```

CI/CD workflows live in `.github/workflows/`:

- `ci.yml` checks formatting, runs `cppcheck`, builds and tests both GIC
  variants plus the host unit test, then uploads build artifacts.
- `release.yml` runs on `v*` tags, builds and tests both GIC variants, packages
  the ELF/disassembly/source bundle with SHA-256 checksums, and creates a
  GitHub release with the generated assets.

Create a release by pushing a version tag:

```sh
git tag v0.1.0
git push github v0.1.0
```

The demo tasks print messages at 1 s, 2 s, and 3 s intervals. The initial
scheduler dump before the scheduler starts shows `Task3`, `Task2`, `Task1`,
and `IdleTask` in ready-queue priority order.

---

## Public API Summary

See `docs/api.md` for full parameter, return-value, and lifecycle
documentation for every prototype.

### Tasks and critical sections (`include/task.h`)

- `TaskHandle_t TaskCreate(const char *name, uint32_t prio, TaskFunction_t code, void *pvParameters, StackType_t *stack, configSTACK_DEPTH_TYPE depth)`
- `void TaskDelete(TaskHandle_t xTask)` / `void TaskDeleteSelf(void)`
- `void TaskSuspend(TaskHandle_t xTask)` / `void TaskResume(TaskHandle_t xTask)`
- `void TaskSetPriority(TaskHandle_t xTask, uint32_t prio)`
- `void TaskCheckStackOverflow(TaskHandle_t xTask)`
- `void TaskUsesFPU(void)`
- `void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)`
- `void EnterCritical(void)`
- `void ExitCritical(void)`

### Scheduler (`include/sched.h`)

- `int SchedulerInit(void)`
- `bool SchedulerIsInitialized(void)`
- `const char *SchedulerCurrentTaskName(void)`
- `void SchedulerStart(void)`
- `void SchedYield(void)`
- `int SchedCheckBlockedTasks(void)`
- `void SchedSleepUntilTicks(uint64_t wakeTimeTicks)`
- `void SchedSleepUntil(uint64_t wakeTimeMS)`
- `void SchedShow(void)`
- `void RescheduleRequest(void)`
- `void RescheduleNow(void)`
- `uint64_t SchedLock(void)` / `void SchedUnlock(uint64_t state)`

### Timer (`include/timer.h`)

- `void TimerStart(void)`
- `void TickSetCallback(TickHandler_t callback)`
- `void timer_handler(void)`
- `void sleep(uint32_t s)`
- `void msleep(uint32_t ms)`
- `uint64_t GetTicks(void)`
- `uint64_t GetTimeMS(void)`

### Configuration and platform

- `include/config.h`: centralized kernel limits, tick rate, time slice, stacks,
  and assertion control.
- `platform/qemu_virt/platform.h`: `void platform_init(void)`.
- `kernel/panic.h`: `void panic(const char *format, ...)`, `void halt(void)`, and
  `KERNEL_ASSERT(condition, message)`.

### Interrupt controller (`drivers/gic.h`, selected driver via `GIC_VERSION`)

- `void gic_initialize(void)`
- `int gic_find_pending_irq(irq_no *irqp)`
- `void gic_eoi(irq_no irq)`
- `void gicd_disable_int(irq_no irq)`
- `void gicd_enable_int(irq_no irq)`
- `void gicd_clear_pending(irq_no irq)`

### UART (`drivers/uart.h`)

- `uint64_t uart_lock(void)` / `void uart_unlock(uint64_t state)`
- `void uart_putc(const char c)`
- `void uart_puts(const char *s)`
- `void uart_puthex(uint64_t n)`
- `void _putchar(char c)`
- `int _write(int file, const char *ptr, int len)`

### Exceptions (`arch/aarch64/exception.h`)

- `void IRQInterrupt(void)`
- `void FIQInterrupt(void)`
- `void SynchronousInterrupt(void)`
- `void SErrorInterrupt(void)`

### AArch64 register accessors (`arch/aarch64/aarch64.h`)

- `uint32_t raw_read_cntfrq_el0(void)` / `void raw_write_cntfrq_el0(uint32_t)`
- `uint64_t raw_read_cntvct_el0(void)`
- `uint64_t raw_read_cntv_cval_el0(void)` / `void raw_write_cntv_cval_el0(uint64_t)`
- `uint32_t raw_read_cntv_ctl(void)`
- `void enable_cntv(void)` / `void disable_cntv(void)`
- `uint64_t raw_read_esr_el1(void)` / `raw_read_elr_el1(void)` /
  `raw_read_far_el1(void)` / `raw_read_spsr_el1(void)`

### Formatted output (`lib/printf/printf.h`)

- `printf_`, `sprintf_`, `snprintf_`, `vsnprintf_`, `vprintf_`, `fctprintf`

## Current Limitations

- Single-core only; secondary cores are parked.
- Static task table (`CONFIG_MAX_TASKS`, including idle) and caller-supplied
  stacks only; no dynamic allocation APIs.
- No IPC primitives (queues, semaphores, mutexes, event groups, notifications).
- Timer tick rate and time slice are compile-time configuration values.
- GIC support is selected at build time; only one driver (GICv2 or GICv3) is
  linked into a given image.
- MMU and caches remain disabled after boot.
- Faults other than SVC yield are treated as fatal, print exception registers
  through the panic path, and halt the CPU.
- UART output locking masks IRQs for the duration of a console write rather
  than using a task-blocking mutex.

