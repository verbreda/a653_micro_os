<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

# a653_micro_os Wiki

Welcome to the `a653_micro_os` wiki — a compact bare-metal AArch64 RTOS/scheduler
for QEMU `virt` and the Cortex-A53 CPU.

## Quick links

- [Architecture](Architecture)
- [API Reference](API-Reference)
- [Porting Guide](Porting-Guide)
- [Configuration](Configuration)
- [Building and Testing](Building-and-Testing)
- [Scheduler, Timer and Interrupts](Scheduler-Timer-and-Interrupts)
- [CI/CD and Releases](CI-CD-and-Releases)

## Highlights

- Single-core AArch64 boot from EL3/EL2/EL1 to EL1
- Static priority-based preemptive scheduler with FIFO at equal priorities
- Task creation, deletion, suspend/resume, priority changes, and sleep/wake
- Per-task stack canaries, critical-section nesting, and lazy FP/SIMD context
- Configurable GICv2/GICv3 interrupt controller drivers
- Architected virtual timer (`CNTV`) tick with missed-tick clamping
- PL011 UART console and freestanding `printf` implementation
- ELF/QEMU tests, host task-queue unit tests, formatting, static analysis, and Doxygen API docs

## Startup sequence

```c
platform_init();      /* board init: interrupt controller, device setup */
sched_init();      /* initialize queues and create the idle task */
app_create_tasks();   /* create application tasks */
timer_start();         /* program the architected virtual timer */
sched_start();     /* select the first task and enter it */
```

## Source layout

```text
app/                 demo application and startup sequence
platform/qemu_virt/  QEMU virt board addresses and platform initialization
arch/aarch64/        boot, exception vectors, context-switch port, CPU registers
drivers/             GICv2/GICv3 interrupt controllers and PL011 UART
kernel/              scheduler, task lifecycle, timer tick, panic, task queues
include/             public kernel headers and centralized configuration
lib/printf/          small freestanding formatted-output library
docs/                architecture, porting, and API documentation
tests/               ELF, QEMU smoke, and host unit tests
```

See the repository `README.md` for the complete feature list, memory map,
boot flow, and build instructions.

## Build and test

```sh
make clean && make
make test
make lint
```

Requires `aarch64-linux-gnu-gcc`, `qemu-system-aarch64`, `python3`, and
optionally `clang-format`, `cppcheck`, and `doxygen` for lint/docs targets.

## License and AI usage

This project is licensed under the MIT License; see the repository `LICENSE`
for the full text. A consolidated summary of the license, third-party
attributions, and the AI usage notice is in `NOTICE.md`.

The project was developed with the assistance of AI coding tools and large
language models; all such output is reviewed and tested by human maintainers
before it is committed. AI tools and models are not authors or copyright
holders.
