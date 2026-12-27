<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

# Architecture

`a653_micro_os` is a small bare-metal AArch64 kernel organized into explicit
layers:

```text
app/                 demo application and startup sequence
platform/qemu_virt/  QEMU virt board addresses and platform initialization
arch/aarch64/        boot, exception vectors, context-switch port, CPU registers
drivers/             GICv2/GICv3 interrupt controllers and PL011 UART
kernel/              scheduler, task lifecycle, timer tick, panic, task queues
include/             public kernel headers and centralized configuration
lib/printf/          small freestanding formatted-output library
```

## Initialization flow

```c
platform_init();      /* board init: interrupt controller, device setup */
sched_init();      /* initialize queues and create the idle task */
app_create_tasks();   /* create application tasks */
timer_start();         /* program the architected virtual timer */
sched_start();     /* select the first task and enter it */
```

The scheduler rejects task creation before `sched_init()` and rejects
duplicate initialization. Runtime assertions in debug/critical paths report
failures through `panic_fatal()`, which masks interrupts, prints diagnostics, and
halts the CPU.

## Tasks and scheduler ownership

- `kernel/tasks.c` owns the TCB table, stack-frame construction, task lifecycle
  APIs (`task_create`, `task_delete`, `task_suspend`, `task_resume`,
  `task_set_priority`), stack-overflow checking, FPU opt-in, and critical-section
  nesting.
- `kernel/sched.c` owns the ready/blocked queues, scheduling policy,
  yield/reschedule handling, tick-based wakeups, and scheduler state.
- `kernel/task_queue.c` is a pure priority-ordered queue module shared by the
  scheduler and host unit tests.
- `kernel/sched_internal.h` defines the narrow interface between task lifecycle
  code and scheduler queue operations.
- `kernel/port.h` defines the symbols shared with `arch/aarch64/portASM.S`.

`SchedulerState_t` tracks `UNINITIALIZED`, `INITIALIZED`, and `RUNNING`.
Blocking, yielding, and task lifecycle operations validate their context with
`KERNEL_ASSERT`.

## Scheduling and time

Ready tasks are ordered by descending numeric priority with FIFO ordering among
equal priorities. Blocked tasks store absolute wake times in timer ticks, and
`timer_handler()` moves expired tasks back to the ready queue. Time-slice
reschedules occur every `CONFIG_TIME_SLICE_TICKS` ticks.

After a long interrupt-masked section, `timer_handler()` clamps the next timer
compare value relative to `CNTVCT_EL0` and accounts for missed ticks instead of
generating a back-to-back interrupt storm.

Boot code masks DAIF early, brings up EL3/EL2 to EL1 as needed, builds minimal
identity-mapped 1GB level-1 block translation tables for QEMU `virt` MMIO and
RAM (in a NOLOAD `.mmu_tables` section outside `.bss`), and enables the MMU and
caches before entering C startup. On a GICv3 TrustZone boot the EL3 path first
sets `GICD_CTLR.DS` so the non-secure EL1 driver can configure the timer PPI;
QEMU's GICv2 model has no `DS` control, so `gic-version=2,secure=on` boots to
EL1 but does not deliver timer interrupts.

Critical sections use a GIC CPU priority mask (`CONFIG_GIC_CRITICAL_PRIORITY_MASK`)
so higher-priority interrupts can remain deliverable, while scheduler/task-queue
operations use `sched_lock()`/`sched_unlock()` for local IRQ masking.

## Exceptions and diagnostics

Unhandled synchronous exceptions, FIQs, and SErrors panic with `ESR_EL1`,
`ELR_EL1`, `FAR_EL1`, `SPSR_EL1`, and the current task name. The default
stack-overflow hook and task exit trap use the same panic path.

## Configuration

All kernel tuning constants live in `include/config.h`:

- task table size and name length
- tick rate and time-slice interval
- minimum task stack size and idle stack size
- default application stack size
- assertion enable flag
