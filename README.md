<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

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
- Per-task critical sections (`task_enter_critical` / `task_exit_critical`)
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
API symbols in headers are documented with Doxygen-style `/** ... */` comments.

| Path | Purpose |
| --- | --- |
| `app/main.c` | Demo application startup sequence and three periodic tasks |
| `app/shell.c` / `.h` | Interactive UART shell task and command handling |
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
| `drivers/uart.c` / `.h` | PL011 UART input/output functions and console lock |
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
| `Doxyfile` | Doxygen configuration for API documentation generation |
| `LICENSE` | MIT license text |
| `NOTICE.md` | License summary, third-party attributions, and AI usage notice |
| `Makefile` | Cross-build, QEMU run/debug, test, format, docs, and lint targets |

## Memory Map and Linker Layout

The linker script places the image in RAM starting at `0x40000000`:

| Region | Location | Notes |
| --- | --- | --- |
| `.boot` / `.text` / `.vectors` | `0x40000000` | Entry is `_boot`; vector table is 2 KiB aligned |
| `.rodata`, `.data`, `.bss` | Follows text | `.bss` and `.sbss` are zeroed by `crt0.S` |
| `.mmu_tables` | Follows bss | 4 KiB-aligned, NOLOAD L1 translation table initialized by `boot.S` (not cleared by `crt0.S`) |
| `.stack` | Follows bss | EL3/EL2/EL1/EL0 stacks with reserved guard bands below each stack; EL1 and EL0 default to 16 KiB each |
| `_end` | End of image | |

The image is linked statically (`-nostdlib -static -nostartfiles`) with entry
point `_boot`.

---

## Boot Flow

1. QEMU starts execution at `_boot` in `arch/aarch64/boot.S`.
2. Only core 0 continues; secondary cores loop on `wfi`.
3. `boot.S` masks DAIF early, then inspects `CurrentEL`:
   - EL3: sets `GICD_CTLR.DS` (GICv3) to collapse the GIC to a single security
     state, sets `SCR_EL3` for a non-secure EL2 AArch64 entry (including HVC
     enable), enters EL2, then continues.
   - EL2: sets `HCR_EL2.RW`, `CPTR_EL2`, `CNTHCTL_EL2`, and `CNTVOFF_EL2`,
     then enters EL1h with interrupts masked.
   - EL1: continues directly to `InitEL1`.
4. `InitEL1` installs the vector table (`VBAR_EL1`), enables FP/SIMD access
   (`CPACR_EL1`), sets up `SP_EL1` (handler/main stack) and `SP_EL0`
   (initial task stack), invalidates caches/TLBs, builds minimal identity-mapped
   1GB level-1 block translation tables (device MMIO window + normal RAM at
   `0x40000000`), and enables the MMU and instruction/data caches.
5. Execution transfers to `_startup` in `crt0.S`, which clears `.sbss` and
   `.bss`, then calls `main()`.
6. `main()` calls `platform_init()`, initializes the scheduler (including the
   idle task), creates the demo tasks, prints the initial scheduler state,
   starts the timer, and calls `sched_start()`.
7. `sched_start()` selects the highest-priority ready task and calls
   `port_start_first_task()`, whose `ERET` enters the first task in EL1t with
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
3. `exception_irq()` in `arch/aarch64/exception.c` acknowledges the interrupt by reading
   `GICC_IAR`, dispatches the timer IRQ if applicable, and writes `GICC_EOIR`.
4. If this was not a nested interrupt and `ullPortYieldRequired` is set, the
   handler restores the interrupted task state, performs a full context save,
   calls `sched_reschedule_now()`, and restores the next task.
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
protected by `sched_lock()`/`sched_unlock()`, which save and restore the DAIF
IRQ-mask state and can be nested. Internal queue helpers used by task lifecycle
code are declared in `kernel/sched_internal.h`.

Configuration constants such as task-table size, tick rate, idle stack depth,
and time-slice interval are centralized in `include/config.h`.

Key behavior:

- Higher numeric priority values run first.
- `sched_init()` returns `0` on success and `-1` on duplicate
  initialization; it creates `IdleTask` at priority 0.
- `task_create()` allocates a free TCB from the static
  `g_tasks[CONFIG_MAX_TASKS]` table (only after scheduler initialization),
  fills the caller-provided stack with `TASK_STACK_FILL_PATTERN`, and
  initializes a 102-word context frame. `pvParameters` is passed in `X0`.
- `sched_start()` requires an initialized scheduler, pops the
  highest-priority ready task, and starts it.
- `sched_reschedule_now()` checks blocked-task wakeups, re-queues the running task
  unless it is blocked, suspended, or deleted, checks stack canaries, and
  selects the highest-priority ready task.
- `sched_yield()` executes `svc #0` for an immediate voluntary switch.
- `sched_sleep_until_ticks()` / `sched_sleep_until()` mark the current task blocked
  with an absolute tick deadline and yield. Blocking inside a critical section
  or interrupt handler triggers an assertion failure.
- `sched_check_blocked_tasks()` moves tasks with `now >= wakeTimeTicks` back to
  the ready queue and returns how many tasks were moved.
- `timer_handler()` requests a reschedule every `CONFIG_TIME_SLICE_TICKS`
  ticks or whenever a blocked task becomes due.
- `task_create()`, `task_delete()`/`task_delete_self()`, `task_suspend()`,
  `task_resume()`, and `task_set_priority()` live in `kernel/tasks.c`. The idle
  task cannot be deleted or suspended.
- `task_check_stack_overflow()` checks the bottom-of-stack canary and saved stack
  pointer; failures invoke `task_stack_overflow_hook()` (weak default
  panics and halts).
- `sched_show()` prints the current running, ready, and blocked tasks.

A task that returns from its entry function branches to an internal exit trap
that panics with the task name instead of returning to address zero. Task
entry points should still loop forever.

FP/SIMD context is saved lazily: `ullPortTaskHasFPUContext` starts at zero for
each task, and a task must call `task_uses_fpu()` (or
`portTASK_USES_FLOATING_POINT()`) before executing FP/SIMD instructions. Context
switches skip the 0x210-byte FPU frame area for tasks that never opt in.

Scheduler-critical APIs validate usage (`sched_init` double init/order,
`sched_start` preconditions, yield/sleep from invalid contexts, and
`sched_show()` before init).

## Timer and Timekeeping

`kernel/timer.c` uses the ARM architected virtual timer:

- `platform_init()` initializes the GIC; `timer_start()` reads `CNTFRQ_EL0`,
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
- `timer_get_ticks()` returns the tick count since startup.
- `timer_get_time_ms()` converts ticks to elapsed milliseconds.
- `timer_sleep(seconds)` and `timer_msleep(milliseconds)` block the current task via
  `sched_sleep_until_ticks()`.

The timer PPI is IRQ 27 on QEMU `virt`, configured level-sensitive with
priority `CONFIG_GIC_TIMER_PRIORITY` and default CPU priority mask
`CONFIG_GIC_PRIORITY_MASK_DEFAULT`.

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

`exception_irq()` in `arch/aarch64/exception.c` dispatches IRQ 27 to `timer_handler()`.

---

## UART and Console Output

`drivers/uart.c` drives the QEMU PL011 UART at `0x09000000` using polling:

- `uart_try_getc()` reads a received character when the receive FIFO is not
  empty, without blocking.
- `uart_putc()` waits for the transmit FIFO flag at offset `0x18`, then writes
  the character data register.
- `uart_puts()` writes a null-terminated string.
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
- `clang-format`, `cppcheck`, and `doxygen` for optional lint/docs targets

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

To exercise the EL3 boot path with TrustZone enabled, QEMU must also expose
EL2 (disabled by default on `virt`), so add `secure=on,virtualization=on`:

```sh
qemu-system-aarch64 -machine virt,gic-version=3,secure=on,virtualization=on \
  -cpu cortex-a53 -m 1G -serial stdio -nographic -nodefaults \
  -kernel build/gic3/kernel.elf
```

The EL3 path fully brings up interrupts only with GICv3: it programs
`GICD_CTLR.DS` from EL3 so the non-secure EL1 driver can own the timer PPI.
QEMU's GICv2 model has no `DS` control, so a `gic-version=2,secure=on` boot
reaches EL1 and runs the scheduler but does not receive timer interrupts;
this configuration is not supported.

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
periodic task wakeups. `make test-secure` additionally boots the GICv3 image
from EL3 with `secure=on,virtualization=on` (skipped when QEMU lacks the
`virtualization` machine property).

Formatting and static analysis:

```sh
make format        # apply clang-format to source and headers
make format-check  # verify formatting without modifying files
make cppcheck      # run cppcheck static analysis
make asm-syntax    # syntax-check AArch64 assembly files
make docs          # generate Doxygen API docs into build/docs
make lint          # format-check + cppcheck + asm-syntax
```

CI/CD workflows live in `.github/workflows/`:

- `ci.yml` checks formatting, runs `cppcheck`, checks assembly syntax,
  generates Doxygen API docs, builds and tests both GIC variants plus the host
  unit test, then uploads build artifacts.
- `release.yml` runs on `v*` tags, builds and tests both GIC variants, packages
  the ELF/disassembly/source bundle with SHA-256 checksums, and creates a
  GitHub release with the generated assets.

Create a release by pushing a version tag:

```sh
git tag v0.1.0
git push github v0.1.0
```

The demo tasks announce their startup and then run continuously: two busy-spin
tasks and one that sleeps between iterations, which exercises the per-task CPU
accounting. The initial scheduler dump before the scheduler starts shows
`Shell`, `Task3`, `Task1`, `Task2`, and `IdleTask` in ready-queue priority
order. The shell task prints a `shell> ` prompt and supports `help`,
`echo <text>`, `ps`, `tasks`, `uptime`, and `clear` commands. `ps` lists every
active task with its state, priority, and cumulative CPU time in milliseconds.

---

## Public API Summary

See `docs/api.md` for full parameter, return-value, and lifecycle
documentation for every prototype.

### Tasks and critical sections (`include/task.h`)

- `TaskHandle_t task_create(const char *name, uint32_t prio, TaskFunction_t code, void *pvParameters, StackType_t *stack, configSTACK_DEPTH_TYPE depth)`
- `void task_delete(TaskHandle_t xTask)` / `void task_delete_self(void)`
- `void task_suspend(TaskHandle_t xTask)` / `void task_resume(TaskHandle_t xTask)`
- `void task_set_priority(TaskHandle_t xTask, uint32_t prio)`
- `void task_check_stack_overflow(TaskHandle_t xTask)`
- `void task_uses_fpu(void)`
- `size_t task_get_all(TaskHandle_t *pTasks, size_t maxTasks)`
- `uint64_t task_get_cpu_time_ticks(TaskHandle_t xTask)`
- `void task_stack_overflow_hook(TaskHandle_t xTask, char *pcTaskName)`
- `void task_enter_critical(void)`
- `void task_exit_critical(void)`

### Scheduler (`include/sched.h`)

- `int sched_init(void)`
- `bool sched_is_initialized(void)`
- `const char *sched_current_task_name(void)`
- `void sched_start(void)`
- `void sched_yield(void)`
- `int sched_check_blocked_tasks(void)`
- `void sched_sleep_until_ticks(uint64_t wakeTimeTicks)`
- `void sched_sleep_until(uint64_t wakeTimeMS)`
- `void sched_show(void)`
- `void sched_reschedule_request(void)`
- `void sched_reschedule_now(void)`
- `uint64_t sched_lock(void)` / `void sched_unlock(uint64_t state)`

### Timer (`include/timer.h`)

- `void timer_start(void)`
- `void timer_set_tick_callback(TickHandler_t callback)`
- `void timer_handler(void)`
- `void timer_sleep(uint32_t s)`
- `void timer_msleep(uint32_t ms)`
- `uint64_t timer_get_ticks(void)`
- `uint64_t timer_get_time_ms(void)`

### Configuration and platform

- `include/config.h`: centralized kernel limits, tick rate, time slice, stacks,
  and assertion control.
- `platform/qemu_virt/platform.h`: `void platform_init(void)`.
- `kernel/panic.h`: `void panic_fatal(const char *format, ...)`, `void panic_halt(void)`, and
  `KERNEL_ASSERT(condition, message)`.

### Interrupt controller (`drivers/gic.h`, selected driver via `GIC_VERSION`)

- `void gic_initialize(void)`
- `int gic_find_pending_irq(irq_no *irqp)`
- `void gic_eoi(irq_no irq)`
- `void gic_disable_int(irq_no irq)`
- `void gic_enable_int(irq_no irq)`
- `void gic_clear_pending(irq_no irq)`
- `void gic_set_priority_mask(uint32_t mask)` / `uint32_t gic_get_priority_mask(void)`

### UART (`drivers/uart.h`)

- `uint64_t uart_lock(void)` / `void uart_unlock(uint64_t state)`
- `bool uart_try_getc(char *c)`
- `void uart_putc(const char c)`
- `void uart_puts(const char *s)`

- `void _putchar(char c)`
- `int _write(int file, const char *ptr, int len)`

### Exceptions (`arch/aarch64/exception.h`)

- `void exception_irq(void)`
- `void exception_fiq(void)`
- `void exception_synchronous(void)`
- `void exception_serror(void)`

### AArch64 register accessors (`arch/aarch64/aarch64.h`)

- `uint32_t aarch64_get_cntfrq_el0(void)`
- `uint64_t aarch64_get_cntvct_el0(void)`
- `uint64_t aarch64_get_cntv_cval_el0(void)` / `void aarch64_set_cntv_cval_el0(uint64_t)`
- `uint32_t aarch64_get_cntv_ctl(void)`
- `void aarch64_enable_cntv(void)` / `void aarch64_disable_cntv(void)`
- `uint64_t aarch64_get_esr_el1(void)` / `aarch64_get_elr_el1(void)` /
  `aarch64_get_far_el1(void)` / `aarch64_get_spsr_el1(void)`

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
- MMU and caches are enabled with a minimal QEMU `virt`-specific identity
  mapping; other boards require their own translation-table setup.
- Faults other than SVC yield are treated as fatal, print exception registers
  through the panic path, and halt the CPU.
- UART output locking masks IRQs for the duration of a console write rather
  than using a task-blocking mutex.

---

## License

This project is licensed under the MIT License; see [`LICENSE`](LICENSE) for the
full text. Every file carries an `SPDX-License-Identifier: MIT` header. A
consolidated summary of the license, third-party attributions, and the AI usage
notice is in [`NOTICE.md`](NOTICE.md).

Third-party code included under the same MIT license:

- `lib/printf/printf.c` and `lib/printf/printf.h`: Copyright (c) 2014-2019
  Marco Paland, PALANDesign Hannover, Germany (MIT). The original copyright
  and license notice in those files is retained verbatim.

---

## AI Usage Notice

This project was developed with the assistance of AI coding tools and large
language models, spanning source code, assembly, build scripts, tests, and
documentation.

- All AI-assisted output is reviewed and tested by human maintainers before it
  is committed, and the project's automated checks (`make lint`, `make test`)
  run on every change in CI.
- AI tools and models are not authors or copyright holders; copyright in the
  project as a whole is held by the project's human contributors, as stated in
  [`LICENSE`](LICENSE).
- AI-assisted output may contain errors and should be evaluated with the same
  care as any other software provided under the MIT License.

This notice is provided for transparency and does not alter the project's
licensing terms.

