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

| File | Purpose |
| --- | --- |
| `boot.S` | Reset entry, secondary-core parking, EL3/EL2/EL1 bring-up, vector base setup, stack setup, MMU/cache initialization, call `_startup` |
| `crt0.S` | Zero `.sbss`/`.bss`, call `main()`, halt if `main()` returns |
| `asm_vectors.S` | AArch64 exception vector table |
| `portASM.S` | Context save/restore, SWI/SVC yield handler, IRQ handler entry/exit |
| `main.c` | Demo application: creates three periodic tasks and starts the scheduler |
| `tasks.c` | TCB allocation, initial stack-frame construction, critical-section nesting |
| `task.h` | Task types, TCB definition, task/critical-section prototypes, port constants |
| `sched.c` / `sched.h` | Scheduler queues, task selection, sleeping/yielding, scheduler printing |
| `timer.c` / `timer.h` | Virtual timer setup, tick handler, tick/millisecond time, sleep helpers |
| `gic.h` | Common GIC API and GICv2/GICv3 build-time selection macro |
| `gic_v2.c` / `gic_v2.h` | GICv2 distributor/CPU-interface MMIO driver |
| `gic_v3.c` / `gic_v3.h` | GICv3 distributor/redistributor/ICC system-register driver |
| `exception.c` / `exception.h` | Top-level IRQ dispatch and fatal-exception handlers |
| `aarch64.c` / `aarch64.h` | AArch64 timer/counter system-register accessors |
| `uart.c` / `uart.h` | PL011 UART output functions and console lock |
| `printf.c` / `printf.h` / `printf_config.h` | Tiny printf/sprintf/snprintf implementation |
| `linker.ld` | Linker script: RAM layout, sections, stacks, entry point |
| `Makefile` | Cross-build, QEMU run/debug targets |

---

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

1. QEMU starts execution at `_boot` in `boot.S`.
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
6. `main()` initializes the scheduler (including the idle task), creates the
   demo tasks, prints the initial scheduler state, configures the timer, and
   calls `SchedulerStart()`.
7. `SchedulerStart()` selects the highest-priority ready task and calls
   `StartFirstTask()`, whose `ERET` enters the first task in EL1t with
   interrupts unmasked.

CPU interrupts remain masked during boot and scheduler setup; the first task's
saved `SPSR` enables them on exception return.

---

## Exception and Interrupt Handling

The vector table in `asm_vectors.S` has 16 entries (2 KiB total), covering:

- Current EL with SP0 (EL1t tasks)
- Current EL with SPx (EL1h handler stack)
- Lower EL AArch64
- Lower EL AArch32

Synchronous exceptions from task context go to `SWIInterruptHandler`, which
handles `SVC #0` yields. IRQ entries go to `IRQInterruptHandler`:

1. Volatile registers, `ELR_EL1`, and `SPSR_EL1` are saved on the EL1 handler
   stack (`SP_EL1`).
2. `ullPortInterruptNesting` is incremented.
3. `IRQInterrupt()` in `exception.c` acknowledges the interrupt by reading
   `GICC_IAR`, dispatches the timer IRQ if applicable, and writes `GICC_EOIR`.
4. If this was not a nested interrupt and `ullPortYieldRequired` is set, the
   handler restores the interrupted task state, performs a full context save,
   calls `RescheduleNow()`, and restores the next task.
5. Otherwise it restores the interrupted context and returns with `ERET`.

Nested interrupts do not trigger a context switch; only the outermost IRQ
handles pending reschedules. FIQ, synchronous faults outside SVC handling, and
SError print a diagnostic and halt.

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

The scheduler keeps two singly linked queues of TCB pointers:

- `g_readyQueue` — runnable tasks, sorted by descending priority (FIFO among
  equal priorities)
- `g_blockedQueue` — sleeping tasks waiting for `wakeTimeMS`

Task state is tracked in `TCB_t::state` (`READY`, `RUNNING`, `BLOCKED`,
`SUSPENDED`, or `UNUSED` for a free TCB slot). Scheduler queue mutations are
protected by `SchedLock()`/`SchedUnlock()`, which save and restore the DAIF
IRQ-mask state and can be nested.

Key behavior:

- Higher numeric priority values run first.
- `SchedulerInit()` creates `IdleTask` at priority 0.
- `TaskCreate()` allocates a free TCB from the static `g_tasks[16]` table,
  fills the caller-provided stack with `TASK_STACK_FILL_PATTERN`, and
  initializes a 102-word context frame. The argument `pvParameters` is passed
  to the task in `X0`.
- `SchedulerStart()` pops the highest-priority ready task and starts it.
- `RescheduleNow()` checks blocked-task wakeups, re-queues the running task
  unless it is blocked, suspended, or deleted, checks task stack canaries, and
  selects the highest-priority ready task.
- `SchedYield()` executes `svc #0` for an immediate voluntary switch.
- `SchedSleepUntil()` marks the current task blocked with an absolute millisecond
  wake time and yields.
- `SchedCheckBlockedTasks()` moves tasks with `now >= wakeTimeMS` back to the
  ready queue and returns how many tasks were moved.
- `timer_handler()` requests a reschedule every 100 ticks (time slicing) or
  whenever a blocked task becomes due.
- `TaskDelete()`/`TaskDeleteSelf()`, `TaskSuspend()`, `TaskResume()`, and
  `TaskSetPriority()` provide task lifecycle management. The idle task cannot
  be deleted or suspended.
- `TaskCheckStackOverflow()` checks the bottom-of-stack canary and saved stack
  pointer; failures invoke `vApplicationStackOverflowHook()` (weak default
  prints the task name and halts).
- `SchedShow()` prints the current running, ready, and blocked tasks.

A task that returns from its entry function branches to an internal exit trap
that prints the task name and halts instead of returning to address zero.
Task entry points should still loop forever.

FP/SIMD context is saved lazily: `ullPortTaskHasFPUContext` starts at zero for
each task, and a task must call `TaskUsesFPU()` (or
`portTASK_USES_FLOATING_POINT()`) before executing FP/SIMD instructions. Context
switches skip the 0x210-byte FPU frame area for tasks that never opt in.

---

## Timer and Timekeeping

`timer.c` uses the ARM architected virtual timer:

- `TimerStart()` initializes the GIC, reads `CNTFRQ_EL0`, computes the reload
  period for `configTICK_RATE_HZ` (default 1000 Hz from `task.h`), programs
  `CNTV_CVAL_EL0`, and enables the virtual timer. It leaves CPU IRQs masked.
- `timer_handler()` runs from the timer IRQ and:
  - increments the 64-bit tick counter,
  - calls the registered tick callback if set,
  - checks blocked-task wakeups,
  - requests rescheduling every 100 ticks or when a task wakes,
  - advances `CNTV_CVAL_EL0` by one period from the previous deadline to avoid
    cumulative drift.
- `GetTicks()` returns the tick count since startup.
- `GetTimeMS()` converts ticks to elapsed milliseconds.
- `sleep(seconds)` and `msleep(milliseconds)` block the current task via
  `SchedSleepUntil()`.

The timer PPI is IRQ 27 on QEMU `virt`, configured level-sensitive with a low
priority (`0xF0`) and priority mask `0xFF`.

---

## Interrupt Controller

The GIC implementation is selected at build time with `GIC_VERSION=2` (default)
or `GIC_VERSION=3`. The common interface is declared in `gic.h`; the selected
source (`gic_v2.c` or `gic_v3.c`) implements the same API.

### GICv2 (`GIC_VERSION=2`)

`gic_v2.c` uses the GICv2 MMIO register layout on QEMU `virt`:

- Distributor base: `0x08000000`
- CPU interface base: `0x08010000`
- Timer PPI: IRQ 27 (`TIMER_IRQ` in `board.h`)

It disables the controller, clears pending/enable state, sets priorities,
targets SPIs to CPU 0, configures the timer PPI level-sensitive, and enables
the distributor and CPU interface. Interrupt acknowledgement reads `GICC_IAR`;
completion writes `GICC_EOIR`.

### GICv3 (`GIC_VERSION=3`)

`gic_v3.c` uses the GICv3 QEMU `virt` layout:

- Distributor base: `0x08000000`
- Redistributor base: `0x080A0000` (stride `0x20000`, CPU0 frame)
- Timer PPI: IRQ 27 in the redistributor SGI/PPI frame

It enables distributor affinity routing (`GICD_CTLR.ARE_NS`) and Group 1
non-secure interrupts, wakes the CPU0 redistributor via `GICR_WAKER`,
configures the redistributor PPI priority/group/configuration/enable registers,
and initializes the CPU interface through `ICC_SRE_EL1`, `ICC_PMR_EL1`,
`ICC_BPR1_EL1`, and `ICC_IGRPEN1_EL1`. Acknowledgement reads `ICC_IAR1_EL1`
and completion writes `ICC_EOIR1_EL1`.

`IRQInterrupt()` in `exception.c` dispatches IRQ 27 to `timer_handler()`.

---

## UART and Console Output

`uart.c` drives the QEMU PL011 UART at `0x09000000` using polling:

- `uart_putc()` waits for the transmit FIFO flag at offset `0x18`, then writes
  the character data register.
- `uart_puts()` writes a null-terminated string.
- `uart_puthex()` prints a 64-bit value in hexadecimal.
- `_putchar()` connects the tiny `printf` implementation to the UART.
- `_write()` provides a stdout/stderr-style byte writer.

`printf.c` implements `printf_`, `sprintf_`, `snprintf_`, `vsnprintf_`,
`vprintf_`, and `fctprintf`; `printf.h` maps standard names to the underscore
variants.

---

## Building and Running

Requirements:

- `aarch64-linux-gnu-gcc` cross toolchain
- `make`
- `qemu-system-aarch64`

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

`make test` builds and tests both GIC configurations (`build/gic2/kernel.elf`
and `build/gic3/kernel.elf`), checks each ELF structure (static link, entry
point, required symbols, 2 KiB-aligned vector table), and runs a QEMU smoke
test for GICv2 (`virt,gic-version=2`) and GICv3 (`virt,gic-version=3`) that
verifies scheduler priority order and periodic task wakeups.

CI/CD workflows live in `.github/workflows/`:

- `ci.yml` builds and tests both GIC variants on pushes and pull requests,
  then uploads the GICv2/GICv3 kernel ELFs and disassemblies as build artifacts.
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

### Tasks and critical sections (`task.h`)

- `TaskHandle_t TaskCreate(const char *name, uint32_t prio, TaskFunction_t code, void *pvParameters, StackType_t *stack, configSTACK_DEPTH_TYPE depth)`
- `void TaskDelete(TaskHandle_t xTask)` / `void TaskDeleteSelf(void)`
- `void TaskSuspend(TaskHandle_t xTask)` / `void TaskResume(TaskHandle_t xTask)`
- `void TaskSetPriority(TaskHandle_t xTask, uint32_t prio)`
- `void TaskCheckStackOverflow(TaskHandle_t xTask)`
- `void TaskUsesFPU(void)`
- `void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)`
- `void EnterCritical(void)`
- `void ExitCritical(void)`
- `void RescheduleNow(void)`

### Scheduler (`sched.h`)

- `void SchedulerInit(void)`
- `void SchedulerStart(void)`
- `void SchedulerAddTask(struct TCB_s *pTask)`
- `void SchedYield(void)`
- `int SchedCheckBlockedTasks(void)`
- `void SchedSleepUntil(uint64_t wakeTimeMS)`
- `void SchedShow(void)`
- `void RescheduleRequest(void)`

### Timer (`timer.h`)

- `void TimerStart(void)`
- `void TickSetCallback(TickHandler_t callback)`
- `void timer_handler(void)`
- `void sleep(uint32_t s)`
- `void msleep(uint32_t ms)`
- `uint64_t GetTicks(void)`
- `uint64_t GetTimeMS(void)`

### Interrupt controller (`gic.h`, selected driver via `GIC_VERSION`)

- `void gic_initialize(void)`
- `int gic_find_pending_irq(irq_no *irqp)`
- `void gic_eoi(irq_no irq)`
- `void gicd_disable_int(irq_no irq)`
- `void gicd_enable_int(irq_no irq)`
- `void gicd_clear_pending(irq_no irq)`

### UART (`uart.h`)

- `uint64_t uart_lock(void)` / `void uart_unlock(uint64_t state)`
- `void uart_putc(const char c)`
- `void uart_puts(const char *s)`
- `void uart_puthex(uint64_t n)`
- `void _putchar(char c)`
- `int _write(int file, const char *ptr, int len)`

### Exceptions (`exception.h`)

- `void IRQInterrupt(void)`
- `void FIQInterrupt(void)`
- `void SynchronousInterrupt(void)`
- `void SErrorInterrupt(void)`

### AArch64 timer registers (`aarch64.h`)

- `uint32_t raw_read_cntfrq_el0(void)` / `void raw_write_cntfrq_el0(uint32_t)`
- `uint64_t raw_read_cntvct_el0(void)`
- `uint64_t raw_read_cntv_cval_el0(void)` / `void raw_write_cntv_cval_el0(uint64_t)`
- `uint32_t raw_read_cntv_ctl(void)`
- `void enable_cntv(void)` / `void disable_cntv(void)`

### Formatted output (`printf.h`)

- `printf_`, `sprintf_`, `snprintf_`, `vsnprintf_`, `vprintf_`, `fctprintf`

---

## Current Limitations

- Single-core only; secondary cores are parked.
- Static task table (16 TCB slots, including idle) and caller-supplied stacks
  only; no dynamic allocation APIs.
- No IPC primitives (queues, semaphores, mutexes, event groups, notifications).
- Timer tick rate is fixed at compile time (default 1000 Hz).
- GIC support is selected at build time; only one driver (GICv2 or GICv3) is
  linked into a given image.
- MMU and caches remain disabled after boot.
- Faults other than SVC yield are treated as fatal and halt the CPU.
- UART output locking masks IRQs for the duration of a console write rather
  than using a task-blocking mutex.
