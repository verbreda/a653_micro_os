#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors

"""QEMU smoke test for a653_micro_os.

Boots the kernel under QEMU and verifies that:
  * scheduler initialization prints the expected ready-task priority order,
  * the shell task starts and announces its prompt,
  * the highest-priority demo task (Task 3) runs before the lower-priority
    tasks, and both lower-priority tasks (Task 1 and Task 2) run,
  * no error diagnostic is printed.

The test exits as soon as all expected lines have been observed (or fails on
timeout), so CI does not need to wait for a full fixed-duration run.
"""

import argparse
import os
import select
import subprocess
import sys
import time


# Lines that must appear in this exact order.
EXPECTED_ORDERED = [
    "Running task: (scheduler not started)",
    'Ready tasks: "Shell", "Task3", "Task1", "Task2", "IdleTask",',
    "Shell ready. Type 'help' for commands.",
    "Task 3 started",
]

# Lines that must each appear somewhere after the ordered prefix. Task 1 and
# Task 2 share the same priority, so their relative startup order is not
# deterministic (it depends on tick timing) and must not be asserted.
EXPECTED_ANY = [
    "Task 1 started",
    "Task 2 started",
]


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elf", default="build/kernel.elf", help="kernel ELF path")
    parser.add_argument("--qemu", default="qemu-system-aarch64", help="QEMU binary")
    parser.add_argument(
        "--gic-version",
        type=int,
        choices=(2, 3),
        default=2,
        help="GIC version passed to QEMU (2 or 3)",
    )
    parser.add_argument("--timeout", type=float, default=15.0, help="timeout in seconds")
    parser.add_argument(
        "--secure",
        action="store_true",
        help="boot from EL3 with TrustZone and EL2 enabled (secure=on,virtualization=on)",
    )
    return parser.parse_args()


def main():
    args = parse_args()

    if not os.path.isfile(args.elf):
        print(f"test_qemu: FAIL: ELF not found: {args.elf}", file=sys.stderr)
        return 1

    machine = f"virt,gic-version={args.gic_version}"
    if args.secure:
        machine += ",secure=on,virtualization=on"

    cmd = [
        args.qemu,
        "-machine",
        machine,
        "-cpu",
        "cortex-a53",
        "-m",
        "1G",
        "-serial",
        "stdio",
        "-nographic",
        "-nodefaults",
        "-kernel",
        args.elf,
    ]

    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        bufsize=0,
    )
    assert proc.stdout is not None
    fd = proc.stdout.fileno()

    data = bytearray()
    aligned = 0
    found_any = set()
    cursor = 0
    deadline = time.monotonic() + args.timeout

    def all_found():
        return aligned >= len(EXPECTED_ORDERED) and len(found_any) >= len(EXPECTED_ANY)

    try:
        while not all_found() and time.monotonic() < deadline:
            if proc.poll() is not None and not select.select([fd], [], [], 0)[0]:
                break

            ready, _, _ = select.select([fd], [], [], 0.25)
            if not ready:
                continue

            chunk = os.read(fd, 4096)
            if not chunk:
                break

            data.extend(chunk)
            text = data.decode("utf-8", errors="replace")
            while aligned < len(EXPECTED_ORDERED):
                pos = text.find(EXPECTED_ORDERED[aligned], cursor)
                if pos < 0:
                    break
                cursor = pos + len(EXPECTED_ORDERED[aligned])
                aligned += 1
            for line in EXPECTED_ANY:
                if line not in found_any and line in text[cursor:]:
                    found_any.add(line)
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()

    output = data.decode("utf-8", errors="replace")

    if "ERROR:" in output:
        print("test_qemu: FAIL: kernel reported an error", file=sys.stderr)
        print(output, file=sys.stderr)
        return 1

    if not all_found():
        if aligned < len(EXPECTED_ORDERED):
            missing = EXPECTED_ORDERED[aligned]
        else:
            missing = next(line for line in EXPECTED_ANY if line not in found_any)
        print(f"test_qemu: FAIL: timed out waiting for {missing!r}", file=sys.stderr)
        print("---- captured serial output ----", file=sys.stderr)
        print(output, file=sys.stderr)
        print("--------------------------------", file=sys.stderr)
        return 1

    total = len(EXPECTED_ORDERED) + len(EXPECTED_ANY)
    suffix = ", EL3 secure boot" if args.secure else ""
    print(
        f"test_qemu: PASS (GICv{args.gic_version}{suffix}, "
        f"matched {total} expected lines)"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
