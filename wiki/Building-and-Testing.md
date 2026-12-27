<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

# Building and Testing

## Requirements

- `aarch64-linux-gnu-gcc` cross toolchain
- GNU `make`
- `qemu-system-aarch64`
- `python3`
- Optional lint/docs tools: `clang-format`, `cppcheck`, `doxygen`

## Build

Default GICv2 image:

```sh
make
```

GICv3 image:

```sh
make clean
make GIC_VERSION=3
```

Outputs:

- `build/kernel.elf` — statically linked ELF image
- `build/kernel.list` — disassembly

The Makefile compiles sources from `app/`, `arch/`, `drivers/`, `kernel/`,
`lib/`, and `platform/`, placing objects under the configured `BUILD_DIR` while
preserving source subdirectories.

## Run and debug

```sh
make run
make debug
# In another terminal:
make connect_debug
```

To exercise the EL3 boot path with TrustZone enabled, pass
`secure=on,virtualization=on` to QEMU (EL2 is disabled by default on `virt`):

```sh
qemu-system-aarch64 -machine virt,gic-version=3,secure=on,virtualization=on \
  -cpu cortex-a53 -m 1G -serial stdio -nographic -nodefaults \
  -kernel build/kernel.elf
```

This works only with a GICv3 build: the EL3 path sets `GICD_CTLR.DS` so the
non-secure EL1 driver can own the timer PPI. QEMU's GICv2 model has no `DS`
control, so `gic-version=2,secure=on` boots to EL1 but receives no timer
interrupts.

## Tests

```sh
make test
```

`make test` runs:

1. **Host task-queue unit test** — `tests/test_task_queue.c` compiled with the
   host compiler; verifies priority ordering, FIFO ordering for equal
   priorities, removal, and pop behavior.
2. **ELF checks** — `tests/test_elf.sh` verifies static linking, entry point
   `0x40000000`, 2 KiB vector-table alignment, and required symbols such as
   `_boot`, `_vector_table`, `sched_init`, `sched_start`,
   `port_start_first_task`, `IRQInterruptHandler`, `task_create`, `gic_initialize`,
   `panic_fatal`, and `platform_init`.
3. **QEMU smoke tests** — `tests/test_qemu.py` boots both GICv2 and GICv3
   images and verifies scheduler priority ordering, task output, and timer
   wakeups. `test-secure` additionally boots the GICv3 image from EL3 with
   `secure=on,virtualization=on` (skipped when QEMU lacks the `virtualization`
   machine property).

Targeted commands:

```sh
make test-host
make test-gic2
make test-gic3
make test-secure
```

## Formatting and static analysis

```sh
make format        # apply clang-format to source and headers
make format-check  # verify formatting without modifying files
make cppcheck      # static analysis with cppcheck
make asm-syntax    # syntax-check AArch64 assembly files
make docs          # generate Doxygen API docs into build/docs
make lint          # format-check + cppcheck + asm-syntax
```

`-Wall -Wextra` is enabled for the cross build. The current tree builds with no
warnings.

## Clean

```sh
make clean
```
