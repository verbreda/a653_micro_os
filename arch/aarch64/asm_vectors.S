/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/*
 * asm_vectors.S - AArch64 exception vector table for a653_micro_os
 *
 * The table must be aligned to 2 KiB (VBAR_EL1 bits [10:0] are RES0).  It
 * consists of 16 fixed-size entries, each 128 bytes (0x80) apart:
 *
 *   Offset   Exception source / type              Handler
 *   ------   ----------------------------------   -----------------------
 *   0x000    Current EL with SP0, synchronous     SWIInterruptHandler
 *   0x080    Current EL with SP0, IRQ             IRQInterruptHandler
 *   0x100    Current EL with SP0, FIQ             exception_fiq
 *   0x180    Current EL with SP0, SError          exception_serror
 *   0x200    Current EL with SPx, synchronous     SWIInterruptHandler
 *   0x280    Current EL with SPx, IRQ             IRQInterruptHandler
 *   0x300    Current EL with SPx, FIQ             exception_fiq
 *   0x380    Current EL with SPx, SError          exception_serror
 *   0x400    Lower EL (AArch64), synchronous      exception_synchronous
 *   0x480    Lower EL (AArch64), IRQ              IRQInterruptHandler
 *   0x500    Lower EL (AArch64), FIQ              exception_fiq
 *   0x580    Lower EL (AArch64), SError           exception_serror
 *   0x600    Lower EL (AArch32), synchronous      exception_synchronous
 *   0x680    Lower EL (AArch32), IRQ              IRQInterruptHandler
 *   0x700    Lower EL (AArch32), FIQ              exception_fiq
 *   0x780    Lower EL (AArch32), SError           exception_serror
 *
 * Tasks execute in EL1t (PSTATE.SP = 0, using SP_EL0), so task SWI/IRQ
 * exceptions select the "Current EL with SP0" group.  Exception handlers run
 * in EL1h (SP_EL1), so nested exceptions from handler context use the
 * "Current EL with SPx" group.  Both synchronous-from-current-EL entries go
 * to SWIInterruptHandler, which verifies that ESR_EL1.EC == SVC before
 * allowing a context switch; other synchronous exceptions spin in its Abort
 * path.  FIQ/Synchronous/SError handlers are implemented in exception.c and
 * halt the CPU after printing a diagnostic.
 *
 * boot.S sets VBAR_EL1 = _vector_table after the EL transition.
 */

.section .vectors, "a"

/* 2 KiB alignment required by VBAR_EL1. */
.align 11
.global _vector_table

_vector_table:
    /*
     * --- Group 0: Current EL with SP0 (EL1t / EL0 stack) ---
     * Used by task-mode SVC yields and by hardware interrupts taken while a
     * task is running in EL1t.
     */
    .align 7
    b       SWIInterruptHandler    /* 0x000: Synchronous (SVC #0 / yield). */
    .align 7
    b       IRQInterruptHandler    /* 0x080: IRQ. */
    .align 7
    b       exception_fiq           /* 0x100: FIQ. */
    .align 7
    b       exception_serror        /* 0x180: SError. */

    /*
     * --- Group 1: Current EL with SPx (EL1h / handler stack) ---
     * Used if an exception is taken while already executing in a handler
     * context (SP_EL1 active), including nested IRQs and SVCs.
     */
    .align 7
    b       SWIInterruptHandler    /* 0x200: Synchronous (SVC #0 / yield). */
    .align 7
    b       IRQInterruptHandler    /* 0x280: IRQ. */
    .align 7
    b       exception_fiq           /* 0x300: FIQ. */
    .align 7
    b       exception_serror        /* 0x380: SError. */

    /*
     * --- Group 2: Lower EL using AArch64 ---
     * Not used by the current single-privilege-level design, but routed to
     * the same handlers so exceptions from a future EL0 task are diagnosable.
     */
    .align 7
    b       exception_synchronous   /* 0x400: Synchronous. */
    .align 7
    b       IRQInterruptHandler    /* 0x480: IRQ. */
    .align 7
    b       exception_fiq           /* 0x500: FIQ. */
    .align 7
    b       exception_serror        /* 0x580: SError. */

    /*
     * --- Group 3: Lower EL using AArch32 ---
     * Not used by this AArch64-only kernel; routed to fatal handlers.
     */
    .align 7
    b       exception_synchronous   /* 0x600: Synchronous. */
    .align 7
    b       IRQInterruptHandler    /* 0x680: IRQ. */
    .align 7
    b       exception_fiq           /* 0x700: FIQ. */
    .align 7
    b       exception_serror        /* 0x780: SError. */

.end
