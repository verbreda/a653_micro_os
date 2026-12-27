<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

# Porting Guide

The kernel is separated from board-specific code. To support another AArch64
platform, provide a platform directory, board header, and matching drivers.

## 1. Platform layer

Create `platform/<name>/` with:

- `board.h` — memory-mapped device bases, interrupt IDs, and board constants.
- `platform.h` / `platform.c` — `void platform_init(void)`; initialize the
  interrupt controller and any board-specific hardware needed before tasks run.
- Add the directory to the include paths and `SRC_DIRS` in `Makefile`.

For QEMU `virt`, `platform_init()` calls `gic_initialize()`.

## 2. Interrupt controller driver

Implement the common API from `drivers/gic.h`:

```c
void gic_initialize(void);
int gic_find_pending_irq(irq_no *irqp);
void gic_eoi(irq_no irq);
void gic_disable_int(irq_no irq);
void gic_enable_int(irq_no irq);
void gic_clear_pending(irq_no irq);
void gic_set_priority_mask(uint32_t mask);
uint32_t gic_get_priority_mask(void);
```

Select the implementation with `GIC_VERSION`. Only the selected source is
compiled into the image.

## 3. UART / console

Provide `uart_lock`, `uart_unlock`, `uart_try_getc`, `uart_putc`,
`uart_puts`, `_putchar`, and `_write` matching `drivers/uart.h`. Move device
addresses from the driver into `board.h`; the QEMU driver uses
`QEMU_VIRT_UART0_DR` and `QEMU_VIRT_UART0_FR`.

## 4. Timer and architecture port

The architected virtual timer uses the accessors in
`arch/aarch64/aarch64.h`. A port needs equivalent timer initialization,
tick handling, and counter reads, plus:

- boot entry symbol `_boot`
- 2 KiB-aligned `_vector_table`
- `port_start_first_task`, `SWIInterruptHandler`, `IRQInterruptHandler`
- context save/restore and the symbols declared in `kernel/port.h`:
  `g_pRunningTask`, `ullPortYieldRequired`, `ullPortInterruptNesting`,
  `ullCriticalNesting`, and `ullPortTaskHasFPUContext`
- `sched_reschedule_now()` called from the outer IRQ/SVC switch path

## 5. Configuration and verification

Adjust `include/config.h` for the platform's tick rate, stack sizes, task limit,
and time slice. Verify with:

```sh
make clean && make test
make lint
```

The ELF structure test in `tests/test_elf.sh` checks the required entry point,
vector alignment, and core symbols.
