/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/*
 * boot.S - AArch64 boot and early CPU initialization for a653_micro_os
 *
 * Entry point: _boot (linked at 0x40000000 by linker.ld)
 *
 * Responsibilities:
 *   1. Keep only CPU core 0 running; park all other cores.
 *   2. Transition EL3 -> EL2 -> EL1 and configure the EL2 controls so that
 *      EL1 executes AArch64 code and can use the virtual timer and FP/SIMD.
 *   3. Install the exception vector table, enable FP/SIMD in CPACR_EL1,
 *      configure the handler stack (SP_EL1) and initial stack (SP_EL0).
 *   4. Disable the MMU and invalidate instruction/data caches.
 *   5. Jump to _startup in crt0.S to clear .bss and call main().
 *
 * Interrupts are intentionally left masked at the end of this file.  The
 * scheduler starts the first task with ERET, which restores the task's saved
 * PSTATE (including unmasked IRQs).
 */

/* Exported symbols. */
.global _prestart                 /* Legacy alias kept for compatibility. */
.global _boot                     /* ELF entry point (see linker.ld). */

.global __el3_stack               /* Top of EL3 stack (linker-defined). */
.global __el2_stack               /* Top of EL2 stack (linker-defined). */
.global __el1_stack               /* Top of EL1 handler/main stack. */
.global __el0_stack               /* Top of EL0/initial task stack. */
.global _vector_table             /* Exception vector table in asm_vectors.S. */

/* Linker symbol aliases used by the boot code. */
.set EL3_stack,   __el3_stack
.set EL2_stack,   __el2_stack
.set EL1_stack,   __el1_stack
.set EL0_stack,   __el0_stack
.set vector_base, _vector_table

.section .boot,"ax"

/* Legacy alias; execution enters at _boot. */
_prestart:
_boot:
    /*
     * Read MPIDR_EL1 and isolate the CPU affinity bits (Aff0).  Only the
     * core whose Aff0 field is zero continues; secondary cores spin in WFI.
     */
    mrs      x0, MPIDR_EL1
    and      x0, x0, #0xFF
    cbz      x0, Core0Continue

/* Secondary cores park here, waking only to execute WFI again. */
NotCore0Forever:
    wfi
    b        NotCore0Forever

Core0Continue:
    /*
     * CurrentEL[3:2] encodes the exception level:
     *   0b0100 = EL1, 0b1000 = EL2, 0b1100 = EL3.
     * Branch to EL2/EL3 setup as needed; EL1 falls straight through.
     */
    mrs      x0, currentEL
    cmp      x0, #0b1000
    beq      InEl2
    blo      InEl1

/*
 * EL3 entry path.
 * Configure SCR_EL3 so that EL2 is non-secure and AArch64, then ERET into
 * InEl2 at EL2h with DAIF masked.  SPSR_EL3 = 0x3C9 selects EL2h (M[3:0]=9)
 * and masks D, A, I and F.
 */
InEl3:
    mov      x0, #(1 << 0)            /* SCR_EL3.NS = 1 (non-secure). */
    orr      x0, x0, #(1 << 10)       /* SCR_EL3.RW = 1 (EL2 executes AArch64). */
    msr      scr_el3, x0
    adr      x0, InEl2
    msr      elr_el3, x0
    mov      x0, #0x3C9               /* EL2h, all interrupt classes masked. */
    msr      spsr_el3, x0
    eret

/*
 * EL2 entry path.
 * Enable AArch64 execution at EL1 (HCR_EL2.RW), allow EL1 access to FP/SIMD
 * (CPTR_EL2=0), allow EL1 access to the physical/virtual timer controls, and
 * clear the virtual counter offset.  Then ERET into InEl1 at EL1h with DAIF
 * masked (SPSR_EL2 = 0x3C5).
 */
InEl2:
    mov      x0, #(1 << 31)           /* HCR_EL2.RW = 1 (EL1 is AArch64). */
    msr      hcr_el2, x0
    msr      cptr_el2, xzr            /* Allow EL1 FPU/SIMD instructions. */
#if defined(GIC_VERSION) && (GIC_VERSION == 3)
    mov      x0, #1
    msr      ICC_SRE_EL2, x0          /* Allow EL1 ICC_*_EL1 system-register access. */
    isb
#endif
    mov      x0, #3                   /* CNTHCTL_EL2: EL1PCTEN=1, EL1PCEN=1. */
    msr      cnthctl_el2, x0
    msr      cntvoff_el2, xzr         /* Virtual counter offset = 0. */
    adr      x0, InEl1
    msr      elr_el2, x0
    mov      x0, #0x3C5               /* EL1h, all interrupt classes masked. */
    msr      spsr_el2, x0
    eret

InEl1:
    b        InitEL1

/*
 * EL1 initialization.
 *
 * At this point we are in EL1h with SP_EL1 active and DAIF masked.  The code
 * installs the vector table, enables FP/SIMD traps, sets both stack banks,
 * disables the MMU/caches, invalidates stale cache contents, and calls the C
 * startup routine.
 */
InitEL1:
    /* Set VBAR_EL1 to the 2 KiB-aligned vector table in asm_vectors.S. */
    ldr      x1, =vector_base
    msr      VBAR_EL1, x1

    /*
     * Set CPACR_EL1.FPEN (bits [21:20]) to 0b11 so that FP/SIMD instructions
     * do not trap from EL1 (and FP/NEON state can be saved/restored).
     */
    mrs      x1, CPACR_EL1
    mov      x0, #(3 << 20)
    orr      x0, x1, x0
    msr      CPACR_EL1, x0

    /*
     * Clear the Debug and FIQ mask bits in DAIF (bits 3 and 0 of the DAIFClr
     * immediate mask).  IRQ and SError remain masked until the first task
     * starts via ERET.
     */
    msr      DAIFClr, #9

    isb

    /*
     * Select the stacks used by:
     *   SP_EL1 (current EL1h) - boot/main code and all exception handlers.
     *   SP_EL0 (EL1t/EL0 bank) - initial value; tasks load their own stack.
     */
    ldr      x2, =EL1_stack
    mov      sp, x2
    ldr      x2, =EL0_stack
    msr      sp_el0, x2

    /* Disable the MMU and data/instruction caches (SCTLR_EL1.M = 0). */
    mov      x1, #0x0
    msr      SCTLR_EL1, x1
    isb

    /* Invalidate all stage-1 translation entries and the instruction cache. */
    tlbi     VMALLE1
    ic       IALLU

    /* Invalidate data caches by set/way before handing off to C code. */
    bl       invalidate_dcaches
    dsb      sy
    isb

    /* Enter crt0.S: clear BSS and call main().  This call should not return. */
    bl       _startup

/*
 * Landing point if _startup unexpectedly returns.  Spin without touching
 * state so a debugger can inspect the failure.
 */
error:
    b        error


/*
 * invalidate_dcaches
 *
 * Invalidate all levels of the data cache by set/way to the point of
 * coherency.  Reads CLIDR_EL1.LoC to determine the last cache level, then for
 * each level uses CCSIDR_EL1 to obtain the line-size, set-count and way-count
 * fields and iterates over every set/way with DC CISW.
 *
 * Inputs:  none
 * Outputs: none (cache invalidation is a side effect)
 * Clobbers: x0-x9 (and their W views)
 * Returns: via RET
 *
 * Note: cache maintenance must be performed while the MMU is disabled and
 * before any cacheable accesses occur at EL1.
 */
invalidate_dcaches:
    dmb      ISH
    mrs      x0, CLIDR_EL1            /* x0 = Cache Level ID Register. */
    ubfx     w2, w0, #24, #3          /* w2 = CLIDR_EL1.LoC (last cache level). */
    cmp      w2, #0                   /* No cache levels present? */
    b.eq     invalidateCaches_end
    mov      w1, #0                   /* w1 = current cache-level iterator. */

invalidateCaches_flush_level:
    /* Extract the 3-bit cache type for this level from CLIDR_EL1. */
    add      w3, w1, w1, lsl #1       /* w3 = w1 * 3. */
    lsr      w3, w0, w3
    ubfx     w3, w3, #0, #3           /* w3 = cache type for level w1. */
    cmp      w3, #2                   /* Type < 2 means no cache at this level. */
    b.lt     invalidateCaches_next_level

    /* Select this cache level in CSSELR_EL1 and read its CCSIDR_EL1. */
    lsl      w4, w1, #1
    msr      CSSELR_EL1, x4           /* Select cache level w1, data/unified. */
    isb                               /* Required before reading CCSIDR. */
    mrs      x4, CCSIDR_EL1

    /* Decode CCSIDR_EL1: line size, set count, and way count. */
    ubfx     w3, w4, #0, #3           /* w3 = CCSIDR LineSize field. */
    add      w3, w3, #2               /* w3 = line-size shift for the DC operand. */
    ubfx     w5, w4, #13, #15         /* w5 = max set index (sets - 1). */
    ubfx     w4, w4, #3, #10          /* w4 = max way index (ways - 1). */
    clz      w6, w4                   /* w6 = 32 - log2(number of ways). */

invalidateCaches_flush_set:
    mov      w8, w4                   /* w8 = way iterator, starts at max way. */

invalidateCaches_flush_way:
    /*
     * Build the DC CISW operand:
     *   bits [1:0] = level w1
     *   index field shifted by log2(line size)
     *   way field shifted by w6
     */
    lsl      w7, w1, #1               /* Fill level field. */
    lsl      w9, w5, w3
    orr      w7, w7, w9               /* Fill index field. */
    lsl      w9, w8, w6
    orr      w7, w7, w9               /* Fill way field. */
    dc       CISW, x7                 /* Invalidate line by set/way. */

    subs     w8, w8, #1               /* Decrement way index. */
    b.ge     invalidateCaches_flush_way
    subs     w5, w5, #1               /* Decrement set index. */
    b.ge     invalidateCaches_flush_set

invalidateCaches_next_level:
    add      w1, w1, #1               /* Advance to next cache level. */
    cmp      w2, w1
    b.gt     invalidateCaches_flush_level

invalidateCaches_end:
    ret

.end
