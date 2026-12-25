#!/usr/bin/env bash
#
# run_tests.sh - run the host-side ELF checks and QEMU smoke test
#
# Usage: ./tests/run_tests.sh

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT_DIR}"

ELF="${ELF:-build/kernel.elf}"
QEMU="${QEMU:-qemu-system-aarch64}"
PYTHON="${PYTHON:-python3}"
QEMU_TIMEOUT="${QEMU_TIMEOUT:-15}"

./tests/test_elf.sh "${ELF}"
"${PYTHON}" ./tests/test_qemu.py --elf "${ELF}" --qemu "${QEMU}" --timeout "${QEMU_TIMEOUT}"
