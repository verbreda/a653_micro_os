#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors

#
# test_elf.sh - basic structural checks on the built bare-metal ELF image
#
# Usage: ./tests/test_elf.sh [path/to/kernel.elf]

set -euo pipefail

ELF="${1:-build/kernel.elf}"
READELF="${READELF:-aarch64-linux-gnu-readelf}"
NM="${NM:-aarch64-linux-gnu-nm}"

fail() {
    echo "test_elf: FAIL: $*" >&2
    exit 1
}

[[ -f "${ELF}" ]] || fail "ELF image not found: ${ELF}"

ELF_HEADER="$("${READELF}" -h "${ELF}")"
ELF_PROGRAM_HEADERS="$("${READELF}" -l "${ELF}")"
ELF_SECTIONS="$("${READELF}" -S "${ELF}")"
SYMBOLS="$("${NM}" "${ELF}")"

# Must be a static, non-PIE bare-metal executable.
grep -q 'Type:.*EXEC' <<< "${ELF_HEADER}" || fail "ELF is not an EXEC image"
if grep -q 'INTERP' <<< "${ELF_PROGRAM_HEADERS}"; then
    fail "ELF contains a dynamic interpreter"
fi
if grep -qE '\.(interp|dynamic|dynsym|dynstr)\b' <<< "${ELF_SECTIONS}"; then
    fail "ELF contains dynamic linking sections"
fi

# Expected entry point from linker.ld.
ENTRY="$(awk '/Entry point address:/ {print $4}' <<< "${ELF_HEADER}")"
[[ "${ENTRY}" == "0x40000000" ]] || fail "unexpected entry point: ${ENTRY}"

# Required symbols for boot, vectors, context switching, and scheduler.
for sym in _boot _vector_table main sched_init sched_start port_start_first_task \
           SWIInterruptHandler IRQInterruptHandler task_create gic_initialize panic_fatal \
           platform_init; do
    grep -qE " [TtBbDd] ${sym}$" <<< "${SYMBOLS}" || fail "missing symbol: ${sym}"
done

# The AArch64 vector table must be 2 KiB aligned (VBAR_EL1 alignment).
VECTOR_ADDR="$(awk '$3 == "_vector_table" {print $1}' <<< "${SYMBOLS}")"
VECTOR_NUM=$((0x${VECTOR_ADDR}))
(( VECTOR_NUM % 2048 == 0 )) || fail "_vector_table is not 2 KiB aligned"

echo "test_elf: PASS (${ELF}, entry ${ENTRY}, vector table at 0x${VECTOR_ADDR})"
