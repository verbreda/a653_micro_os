<!--
SPDX-License-Identifier: MIT
Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
-->

# CI/CD and Releases

## CI workflow

`.github/workflows/ci.yml` runs on pushes to `main`, pull requests, and manual
dispatch:

1. Install AArch64 cross toolchain, QEMU, Python, `clang-format`, `cppcheck`, and `doxygen`
2. `make format-check`
3. `make cppcheck`
3a. `make asm-syntax` and `make docs`
4. `make clean && make`
5. `make test` (host queue test, ELF checks, GICv2 QEMU test, GICv3 QEMU test)
6. Upload kernel ELF and disassembly artifacts for the default build, GICv2,
   and GICv3

## Release workflow

`.github/workflows/release.yml` runs on tags matching `v*`:

1. Install toolchain, QEMU, and Python
2. Build and test both GIC variants
3. Package GICv2/GICv3 ELFs and disassembly listings, source directories,
   README, TODO, Makefile, and linker script into a `.tar.gz`
4. Generate `SHA256SUMS.txt`
5. Create or update the GitHub release and upload all assets

Create a release:

```sh
git tag v0.1.0
git push github v0.1.0
```

## Local pre-push checks

Run the same core checks locally before pushing:

```sh
make format-check
make cppcheck
make clean && make test
```

For formatting fixes:

```sh
make format
```
