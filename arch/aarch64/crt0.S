/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/*
 * crt0.S - Minimal bare-metal C runtime startup for a653_micro_os
 *
 * Called from boot.S after the CPU has been configured at EL1 and the stacks
 * and vector table have been installed.  This file:
 *   1. Clears the .sbss (small BSS) and .bss sections.
 *   2. Sets argc/argv to safe values for freestanding main().
 *   3. Calls main().
 *   4. Halts in WFE if main() ever returns.
 *
 * The linker script (linker.ld) provides the section-bound symbols used here:
 *   __sbss_start, __sbss_end, __bss_start__, __bss_end__
 *
 * Both BSS sections are zeroed 8 bytes at a time; linker.ld aligns section
 * boundaries to 8/64 bytes, so every address accessed is 8-byte aligned.
 * This file does not preserve registers across _startup because it calls the
 * C entry point as the final step and never returns.
 */

/*
 * Legacy CRT .got2 section placeholder.  The bounds pointers below are kept
 * in a writable section in case a future toolchain setup requires a small
 * GOT-like table; no global constructors are currently run.
 */
.section ".got2","aw"
.align 2

/*
 * Legacy libc constructor/destructor hooks.  They are declared for
 * compatibility with toolchains that expect these symbols, but the project
 * does not link libc and does not call them (see the TODOs in _startup).
 */
.globl __libc_fini_array
.globl __libc_init_array

.text

/*
 * Pointer-sized constants holding the BSS bounds.  Loading them with
 * `ldr xN, label` loads the address stored in the literal pool entry.
 * The pool must be 8-byte aligned because 64-bit LDR-literal requires it.
 */
.align 3

.Lsbss_start:
    .quad __sbss_start

.Lsbss_end:
    .quad __sbss_end

.Lbss_start:
    .quad __bss_start__

.Lbss_end:
    .quad __bss_end__


/*
 * Legacy constant retained from early reference startup code; unused by
 * this project.
 */
.set APU_PWRCTL, 0xFD5C0090

    .globl _startup
/*
 * _startup
 *
 * Inputs:  x0-x30 are not required to contain meaningful values.
 * Outputs: never returns on success (jumps to main(), then halts).
 * Clobbers: x0, x1, x2, x30, and all caller-saved registers used by main().
 */
_startup:
    mov      x0, #0                   /* Value used to fill BSS (zero). */

    /*
     * Clear .sbss ([__sbss_start, __sbss_end)).  The loop stores one 64-bit
     * zero per iteration and post-increments the pointer byte offset.
     */
    ldr      x1, .Lsbss_start         /* x1 = start of .sbss. */
    ldr      x2, .Lsbss_end           /* x2 = end of .sbss. */

.Lloop_sbss:
    cmp      x1, x2
    bge      .Lenclsbss               /* No .sbss bytes to clear. */
    str      x0, [x1], #8             /* Store zero, advance x1 by 8 bytes. */
    b        .Lloop_sbss

.Lenclsbss:
    /*
     * Clear .bss ([__bss_start__, __bss_end__)) the same way.
     */
    ldr      x1, .Lbss_start          /* x1 = start of .bss. */
    ldr      x2, .Lbss_end            /* x2 = end of .bss. */

.Lloop_bss:
    cmp      x1, x2
    bge      .Lenclbss                /* No .bss bytes to clear. */
    str      x0, [x1], #8             /* Store zero, advance x1 by 8 bytes. */
    b        .Lloop_bss

.Lenclbss:
    /*
     * Global constructors are not used in this bare-metal C build.
     * If C++ support is enabled later, call __libc_init_array here.
     */

    /* Provide valid argc/argv values (both zero) to main(). */
    mov      x0, #0
    mov      x1, #0

    /* Transfer control to the C application. */
    bl       main

    /*
     * Bare-metal main() is not expected to return.  If it does, wait for
     * events forever; WFE reduces power while still responding to debug.
     */
.Lhalt:
    wfe
    b        .Lhalt

/* Unreachable legacy label retained from the reference startup file. */
.Lexit:
    b        .Lexit

/* Define the size of the _startup function for ELF/debug metadata. */
.Lstart:
    .size _startup, .Lstart - _startup
