# a653_micro_os

A small bare-metal AArch64 RTOS/scheduler for QEMU's `virt` machine and the
Cortex-A53 CPU. It implements a static, priority-based preemptive scheduler,
an AArch64 context-switch port, a GICv2 interrupt controller driver, an
architected virtual-timer tick, and a simple PL011 UART console.

The code is intentionally compact and self-contained: it builds with a
cross-GCC toolchain and no host operating system or standard library, and it
runs directly from QEMU `-kernel`.

---

## Features

- AArch64 boot from EL3/EL2/EL1 down to EL1, single-core bring-up
- Static task control blocks and task stacks (up to 16 tasks)
- Priority-based preemptive scheduling; higher numeric priority runs first
- Ready and blocked task queues with absolute-time sleep support
- EL1t tasks with separate EL1h handler stack
- Full GPR context save/restore plus ELR/SPSR, FP/SIMD (`Q0-Q31`, `FPCR`,
  `FPSR`), and per-task critical-section nesting
- Per-task critical sections (`EnterCritical` / `ExitCritical`)
- ARM architected virtual timer (`CNTV`) tick
- GICv2 distributor/CPU-interface initialization, IAR acknowledge and EOIR
  completion, IRQ nesting counter
- PL011 UART polling output and small `printf` implementation
- Static-link bare-metal Makefile build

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
| `gic_v3.c` / `gic_v3.h` | GIC distributor/CPU-interface driver (GICv2 MMIO layout) |
| `exception.c` / `exception.h` | Top-level IRQ dispatch and fatal-exception handlers |
| `aarch64.c` / `aarch64.h` | AArch64 timer/counter system-register accessors |
| `uart.c` / `uart.h` | PL011 UART output functions |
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
| `.heap` | Follows bss | Reserved region; no heap allocator is currently used |
| `.stack` | Follows heap | EL3/EL2/EL1/EL0 stacks; EL1 and EL0 default to 16 KiB each |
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

Key behavior:

- Higher numeric priority values run first.
- `SchedulerInit()` creates `IdleTask` at priority 0.
- `TaskCreate()` allocates a TCB from the static `g_tasks[16]` table and
  initializes a 102-word context frame on the caller-provided stack.
- `SchedulerStart()` pops the highest-priority ready task and starts it.
- `RescheduleNow()` checks blocked-task wakeups, re-queues the running task
  unless it is blocked, and selects the highest-priority ready task.
- `SchedYield()` executes `svc #0` for an immediate voluntary switch.
- `SchedSleepUntil()` marks the current task blocked with an absolute millisecond
  wake time and yields.
- `SchedCheckBlockedTasks()` moves tasks with `now >= wakeTimeMS` back to the
  ready queue and returns how many tasks were moved.
- `timer_handler()` requests a reschedule every 100 ticks (time slicing) or
  whenever a blocked task becomes due.
- `SchedShow()` prints the current running, ready, and blocked tasks.

A task that returns from its entry function has no cleanup handler; task
entry points are expected to loop forever.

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

`gic_v3.c` currently implements the GICv2 MMIO register layout used by QEMU's
`virt` machine with `gic-version=2` (despite the `gic_v3` naming):

- Distributor base: `0x08000000`
- CPU interface base: `0x08010000`
- Timer PPI: IRQ 27 (`TIMER_IRQ` in `board.h`)

`gic_v3_initialize()` disables the controller, clears pending and enables
state, lowers all priorities, targets SPIs to CPU 0, enables the distributor
and CPU interface, configures IRQ 27 level-triggered, sets its priority and
target, and enables it.

Interrupt acknowledgement reads `GICC_IAR`; completion writes `GICC_EOIR`.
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

Build:

```sh
make
```

This produces `build/kernel.elf` (statically linked) and `build/kernel.list`
(disassembly).

Run in QEMU:

```sh
make run
```

Equivalent QEMU command:

```sh
qemu-system-aarch64 -machine virt -cpu cortex-a53 -m 1G \
  -serial stdio -nographic -nodefaults -kernel build/kernel.elf
```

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

`make test` builds the kernel, checks the ELF structure (static link, entry
point, required symbols, 2 KiB-aligned vector table), and runs a QEMU smoke
test that verifies scheduler priority order and periodic task wakeups.

CI/CD workflows live in `.github/workflows/`:

- `ci.yml` builds and tests pushes and pull requests, then uploads the kernel
  ELF and disassembly as build artifacts.
- `release.yml` runs on `v*` tags, builds and tests the kernel, packages the
  ELF/disassembly/source bundle with SHA-256 checksums, and creates a GitHub
  release with the generated assets.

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

- `TaskHandle_t TaskCreate(const char *name, uint32_t prio, TaskFunction_t code, StackType_t *stack, configSTACK_DEPTH_TYPE depth)`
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

### Interrupt controller (`gic_v3.h`)

- `void gic_v3_initialize(void)`
- `int gic_v3_find_pending_irq(irq_no *irqp)`
- `void gic_v3_eoi(irq_no irq)`
- `void gicd_disable_int(irq_no irq)`
- `void gicd_enable_int(irq_no irq)`
- `void gicd_clear_pending(irq_no irq)`

### UART (`uart.h`)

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
- Static task table and stacks only; no dynamic allocation APIs.
- No IPC primitives (queues, semaphores, mutexes, event groups, notifications).
- No task delete/suspend/resume/priority-change APIs.
- Task entry functions take no argument and must not return.
- Timer tick rate is fixed at compile time (default 1000 Hz).
- GIC driver is GICv2 MMIO only; GICv3 redistributor/ICC system-register
  support is not implemented.
- MMU and caches remain disabled after boot.
- Faults other than SVC yield are treated as fatal and halt the CPU.
