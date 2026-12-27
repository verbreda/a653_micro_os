<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

# Configuration

All kernel tuning values are centralized in `include/config.h`.

| Macro | Default | Description |
| --- | --- | --- |
| `CONFIG_MAX_TASKS` | 16 | Number of TCB slots, including the idle task |
| `CONFIG_MAX_TASK_NAME_LEN` | 32 | Task name buffer length including NUL |
| `CONFIG_TICK_RATE_HZ` | 1000 | Timer interrupt/tick rate in Hz |
| `CONFIG_MIN_STACK_WORDS` | 256 | Minimum task stack depth in `StackType_t` words |
| `CONFIG_IDLE_STACK_WORDS` | 512 | Idle task stack depth in words |
| `CONFIG_DEFAULT_TASK_STACK_WORDS` | 1280 | Default stack size used by the demo application |
| `CONFIG_TIME_SLICE_TICKS` | 1 | Ticks between time-slice reschedule requests |
| `CONFIG_ENABLE_ASSERTIONS` | 1 | Enable `KERNEL_ASSERT` lifecycle/context checks |

## Build-time options

- `GIC_VERSION=2` (default) or `GIC_VERSION=3` selects the GIC driver source
  compiled into the image.
- `MACHINE=virt` (default) selects the QEMU machine used by `make run`/`debug`.
- `CPU=cortex-a53` selects the target CPU for compiler and QEMU flags.
- `BUILD_DIR` controls the output directory (`build/gic2` and `build/gic3` for
  the dual-GIC test target).

## GICv2/GICv3 selection

`drivers/gic.h` checks `GIC_VERSION` and each driver header rejects mismatched
builds. Only `drivers/gic_v2.c` or `drivers/gic_v3.c` is linked into a given
image.

## Compile-time behavior

- Assertions can be disabled by defining `CONFIG_ENABLE_ASSERTIONS=0` before
  compilation (or changing `include/config.h`). Disabling assertions removes
  context and lifecycle checks in blocking, yielding, critical sections, and
  scheduler startup.
- Timer and sleep helpers convert between ticks and milliseconds using
  `CONFIG_TICK_RATE_HZ`. Blocking deadlines are stored internally in ticks.

## GIC priorities and critical-section masking

- `CONFIG_GIC_TIMER_PRIORITY` — GIC priority assigned to the timer PPI.
- `CONFIG_GIC_CRITICAL_PRIORITY_MASK` — CPU priority mask programmed by
  `task_enter_critical()` (priority numbers greater than or equal to this mask
  are blocked; higher-priority interrupts remain deliverable).
- `CONFIG_GIC_PRIORITY_MASK_DEFAULT` — uncritical CPU priority mask (default
  allows all interrupt priorities).
