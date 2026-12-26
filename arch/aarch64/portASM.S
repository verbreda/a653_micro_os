/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/*
 * portASM.S - AArch64 context switching and exception entry/exit port
 *
 * Runtime execution model:
 *   - Tasks execute at EL1t (PSTATE.SP = 0), so their stack is SP_EL0.
 *   - Kernel/startup code and exception handlers execute at EL1h using the
 *     separate SP_EL1 handler stack.
 *   - On exception entry from a task, the CPU switches to EL1h/SP_EL1;
 *     SWIInterruptHandler/IRQInterruptHandler then save the task context on
 *     the task's SP_EL0 stack and store the new SP in the TCB.
 *   - All context switches happen with interrupts masked (exception entry
 *     sets DAIF.I and ERET restores the target task's PSTATE/DAIF).
 *
 * Symbols expected from C:
 *   g_pRunningTask              - pointer to the currently selected TCB.
 *                                 Its first field (offset 0) must be
 *                                 pxTopOfStack, where this file stores SP.
 *   ullCriticalNesting          - current task's critical-section depth; saved
 *                                 in the task frame and restored on switch.
 *   ullPortInterruptNesting     - IRQ nesting depth; only the outermost IRQ
 *                                 performs a context switch.
 *   ullPortYieldRequired        - non-zero requests a switch at IRQ exit.
 *   ullPortTaskHasFPUContext    - non-zero when the current task uses FP/SIMD
 *                                 and its Q/FP registers must be saved/restored.
 *   exception_irq                - C IRQ dispatcher (IAR/EOI and device work).
 *   sched_reschedule_now               - C scheduler decision function.
 *
 * Caller/callee ABI:
 *   The C handlers are compiled for the standard AArch64 AAPCS64, so
 *   X19-X28 (and the low 64 bits of Q8-Q15) are callee-saved by C.  The IRQ
 *   path saves all caller-clobbered GPRs before calling exception_irq; a full
 *   save including callee-saved state is performed by SAVE_CONTEXT only when
 *   a context switch is actually requested.
 *
 * ---------------------------------------------------------------------------
 * Full task context frame (saved on the task's SP_EL0 stack)
 * ---------------------------------------------------------------------------
 * SAVE_CONTEXT pushes downward, so the saved SP points at the lowest address:
 *
 *   Offset   Size   Contents
 *   0x000    0x020  Q30, Q31
 *   0x020    0x020  Q28, Q29
 *   ...             ... (descending pairs; only stored if FPU flag is set) ...
 *   0x1E0    0x020  Q0, Q1
 *   0x200    0x008  FPCR (stored only if FPU flag is set)
 *   0x208    0x008  FPSR (stored only if FPU flag is set)
 *   0x210    0x008  FPU-context-used flag (0 or 1)
 *   0x218    0x008  ullCriticalNesting value
 *   0x220    0x008  ELR_EL1 (return address / task entry point)
 *   0x228    0x008  SPSR_EL1 (task PSTATE / exception return state)
 *   0x230    0x010  X30, XZR pad
 *   0x240    0x010  X28, X29
 *   ...             ... (descending pairs) ...
 *   0x320    0x010  X0, X1
 *   -----------------------------------------------------------------------
 *   Total frame size: 0x330 bytes = 816 bytes = 102 64-bit words.
 *
 * The FPU area (Q0-Q31, FPCR, FPSR) always occupies its 0x210-byte slot in
 * the frame, but is only written/read when the task's FPU-used flag is set.
 * Tasks opt in by calling task_uses_fpu() before executing FP/SIMD code.
 *
 * tasks.c builds the initial frame with the same size and layout
 * (INITIAL_FRAME_WORDS = 102, ELR index 68, SPSR index 69).  Keeping these
 * layouts in sync is required for correct task startup and switching.
 */

.text

/* External C symbols referenced by the port. */
.extern g_pRunningTask
.extern sched_reschedule_now
.extern exception_irq
.extern ullPortInterruptNesting
.extern ullCriticalNesting
.extern ullPortYieldRequired
.extern ullPortTaskHasFPUContext

/* Symbols exported to the vector table and scheduler. */
.global IRQInterruptHandler
.global SWIInterruptHandler
.global port_start_first_task


/*
 * SAVE_CONTEXT
 *
 * Save the complete interrupted/running task context onto the current task's
 * SP_EL0 stack and record the resulting stack pointer in
 * g_pRunningTask->pxTopOfStack.
 *
 * Preconditions:
 *   - SP_EL1 (handler stack) is active on entry (SPSEL = 1).
 *   - g_pRunningTask points to a valid TCB whose first field is pxTopOfStack.
 *   - The caller already saved any live temporary registers it needs.
 *
 * Postconditions:
 *   - The task frame (0x330 bytes) is at the lowest address of the task stack.
 *   - The saved SP is stored at *(g_pRunningTask) (offset 0 of the TCB).
 *   - SPSEL is restored to 1 (handler stack active).
 *   - ELR_EL1/SPSR_EL1 are unchanged and remain valid for resumption.
 *
 * Clobbers: X0, X1, X2, X4 (in addition to SP/SPSEL).
 */
.macro SAVE_CONTEXT
    /* Select the task stack bank (SP_EL0); continue using SP as its alias. */
    MSR     SPSEL, #0

    /* Save X0-X30 plus one zero pad word as 16 register pairs. */
    STP     X0, X1, [SP, #-0x10]!
    STP     X2, X3, [SP, #-0x10]!
    STP     X4, X5, [SP, #-0x10]!
    STP     X6, X7, [SP, #-0x10]!
    STP     X8, X9, [SP, #-0x10]!
    STP     X10, X11, [SP, #-0x10]!
    STP     X12, X13, [SP, #-0x10]!
    STP     X14, X15, [SP, #-0x10]!
    STP     X16, X17, [SP, #-0x10]!
    STP     X18, X19, [SP, #-0x10]!
    STP     X20, X21, [SP, #-0x10]!
    STP     X22, X23, [SP, #-0x10]!
    STP     X24, X25, [SP, #-0x10]!
    STP     X26, X27, [SP, #-0x10]!
    STP     X28, X29, [SP, #-0x10]!
    STP     X30, XZR, [SP, #-0x10]!

    /* Save the exception return address and saved program status. */
    MRS     X0, ELR_EL1
    MRS     X1, SPSR_EL1
    STP     X0, X1, [SP, #-0x10]!

    /*
     * Save the current task's FPU-usage flag and critical-section nesting
     * count.  Layout is [fpu_used, critical_nesting] at low/high addresses.
     */
    LDR     X0, ullCriticalNestingConst
    LDR     X1, [X0]
    LDR     X2, ullPortTaskHasFPUContextConst
    LDR     X2, [X2]
    STP     X2, X1, [SP, #-0x10]!

    /* Reserve the fixed-size FPU frame slot below the flags. */
    SUB     SP, SP, #0x210

    /* Skip FP/SIMD state entirely for tasks that never opted in. */
    CBZ     X2, 1f

    /* Save floating-point control/status and all Q0-Q31 SIMD/FP registers. */
    ADD     X4, SP, #0x200
    MRS     X0, FPCR
    MRS     X1, FPSR
    STP     X0, X1, [X4]

    STP     Q30, Q31, [SP]
    STP     Q28, Q29, [SP, #0x20]
    STP     Q26, Q27, [SP, #0x40]
    STP     Q24, Q25, [SP, #0x60]
    STP     Q22, Q23, [SP, #0x80]
    STP     Q20, Q21, [SP, #0xA0]
    STP     Q18, Q19, [SP, #0xC0]
    STP     Q16, Q17, [SP, #0xE0]
    STP     Q14, Q15, [SP, #0x100]
    STP     Q12, Q13, [SP, #0x120]
    STP     Q10, Q11, [SP, #0x140]
    STP     Q8, Q9, [SP, #0x160]
    STP     Q6, Q7, [SP, #0x180]
    STP     Q4, Q5, [SP, #0x1A0]
    STP     Q2, Q3, [SP, #0x1C0]
    STP     Q0, Q1, [SP, #0x1E0]

1:
    /* Load g_pRunningTask and store the saved task SP in TCB offset 0. */
    LDR     X0, g_pRunningTaskConst
    LDR     X1, [X0]                  /* X1 = g_pRunningTask (TCB pointer). */
    MOV     X0, SP                    /* X0 = saved task SP_EL0. */
    STR     X0, [X1]                  /* TCB->pxTopOfStack = SP. */

    /* Select the handler stack bank again before returning to C/assembly. */
    MSR     SPSEL, #1
.endm


/*
 * RESTORE_CONTEXT
 *
 * Restore the task referenced by g_pRunningTask from its SP_EL0 stack and
 * enter it with ERET.  This macro never returns to the caller on success.
 *
 * Preconditions:
 *   - g_pRunningTask points to the TCB of the task to resume.
 *   - TCB->pxTopOfStack points to a complete 0x330-byte frame.
 *   - Interrupts are masked while the switch is in progress.
 *
 * Behavior:
 *   - Switches to SP_EL0, loads the saved SP from the TCB, and pops the
 *     frame in exact reverse order of SAVE_CONTEXT.
 *   - Restores per-task critical nesting and FPU-usage flag; FPCR/FPSR and
 *     Q0-Q31 are restored only when the saved FPU-usage flag is non-zero.
 *   - Restores ELR/SPSR and all GPRs.
 *   - Restores SP_EL1 (SPSEL = 1) before ERET; ERET then restores the task's
 *     PSTATE (including SP_EL0 selection and DAIF) from SPSR_EL1.
 *
 * Clobbers: all GPRs and Q registers (they are overwritten with the restored
 * task context); X2/X3/X4 are used as temporary registers before X0-X30 are
 * popped from the frame.
 */
.macro RESTORE_CONTEXT
    /* Ensure all prior memory accesses are visible before loading context. */
    DSB     SY
    ISB     SY

    /* Select the task stack bank and load the task's saved SP. */
    MSR     SPSEL, #0
    LDR     X0, g_pRunningTaskConst
    LDR     X1, [X0]
    LDR     X0, [X1]                  /* X0 = TCB->pxTopOfStack. */
    MOV     SP, X0

    /*
     * Read the FPU flag and critical nesting count from the frame.  The
     * offset (0x210) is outside LDP's 7-bit scaled range, so use X4 to form
     * the address.
     */
    ADD     X4, SP, #0x210
    LDP     X2, X3, [X4]              /* X2 = FPU flag, X3 = nesting count. */
    LDR     X0, ullCriticalNestingConst
    STR     X3, [X0]
    LDR     X0, ullPortTaskHasFPUContextConst
    STR     X2, [X0]

    /* Restore FP/SIMD state only for tasks that opted into FPU context. */
    CBZ     X2, 1f
    ADD     X4, SP, #0x200
    LDP     X0, X1, [X4]
    MSR     FPCR, X0
    MSR     FPSR, X1

    LDP     Q30, Q31, [SP]
    LDP     Q28, Q29, [SP, #0x20]
    LDP     Q26, Q27, [SP, #0x40]
    LDP     Q24, Q25, [SP, #0x60]
    LDP     Q22, Q23, [SP, #0x80]
    LDP     Q20, Q21, [SP, #0xA0]
    LDP     Q18, Q19, [SP, #0xC0]
    LDP     Q16, Q17, [SP, #0xE0]
    LDP     Q14, Q15, [SP, #0x100]
    LDP     Q12, Q13, [SP, #0x120]
    LDP     Q10, Q11, [SP, #0x140]
    LDP     Q8, Q9, [SP, #0x160]
    LDP     Q6, Q7, [SP, #0x180]
    LDP     Q4, Q5, [SP, #0x1A0]
    LDP     Q2, Q3, [SP, #0x1C0]
    LDP     Q0, Q1, [SP, #0x1E0]

1:
    /* Skip the FPU slot and the flag/critical pair to reach ELR/SPSR. */
    ADD     SP, SP, #0x220

    /* Restore exception return address and saved PSTATE. */
    LDP     X0, X1, [SP], #0x10       /* X0 = ELR, X1 = SPSR. */
    MSR     SPSR_EL1, X1
    MSR     ELR_EL1, X0

    /* Restore X0-X30 in reverse push order. */
    LDP     X30, XZR, [SP], #0x10
    LDP     X28, X29, [SP], #0x10
    LDP     X26, X27, [SP], #0x10
    LDP     X24, X25, [SP], #0x10
    LDP     X22, X23, [SP], #0x10
    LDP     X20, X21, [SP], #0x10
    LDP     X18, X19, [SP], #0x10
    LDP     X16, X17, [SP], #0x10
    LDP     X14, X15, [SP], #0x10
    LDP     X12, X13, [SP], #0x10
    LDP     X10, X11, [SP], #0x10
    LDP     X8, X9, [SP], #0x10
    LDP     X6, X7, [SP], #0x10
    LDP     X4, X5, [SP], #0x10
    LDP     X2, X3, [SP], #0x10
    LDP     X0, X1, [SP], #0x10

    /*
     * Restore SP_EL1 as the active stack bank before ERET.  ERET itself
     * switches to the target task's SP (SP_EL0) according to SPSR_EL1.SP.
     */
    MSR     SPSEL, #1
    ERET
.endm


/******************************************************************************
 * SWIInterruptHandler
 *
 * Synchronous-exception entry for SVC calls (both SP0 and SPx vector groups
 * point here).  sched_yield()/sched_sleep_until() execute SVC #0 to request a
 * context switch.
 *
 * Flow:
 *   1. SAVE_CONTEXT stores the calling task on its SP_EL0 stack.
 *   2. ESR_EL1.EC is checked; 0x15 identifies an AArch64 SVC instruction.
 *   3. Non-SVC synchronous exceptions enter Abort (spin) to preserve state
 *      for a debugger instead of attempting a switch.
 *   4. sched_reschedule_now() updates g_pRunningTask.
 *   5. RESTORE_CONTEXT resumes the selected task; when the same task is
 *      selected, execution continues at the instruction after SVC.
 *****************************************************************************/
.align 8
.type SWIInterruptHandler, %function
SWIInterruptHandler:
    SAVE_CONTEXT

    /* ESR_EL1.EC is bits [31:26]; 0x15 = SVC from AArch64. */
    MRS     X0, ESR_EL1
    LSR     X1, X0, #26
    CMP     X1, #0x15
    B.NE    Abort

    /* Select the next task, then enter it (or resume after SVC). */
    BL      sched_reschedule_now
    RESTORE_CONTEXT

/* Fatal stop for unexpected synchronous exceptions taken on this entry. */
Abort:
    B       .


/******************************************************************************
 * port_start_first_task
 *
 * Called by sched_start() after the first task has been selected and
 * g_pRunningTask is valid.  Ensures scheduler memory writes are visible and
 * restores the first task context.  This function does not return.
 *****************************************************************************/
.align 8
.type port_start_first_task, %function
port_start_first_task:
    DSB     SY
    ISB     SY
    RESTORE_CONTEXT


/******************************************************************************
 * IRQInterruptHandler
 *
 * IRQ exception entry/exit for the SP0 (task) and SPx (handler) vector
 * groups.  The CPU has switched to EL1h/SP_EL1 on entry and interrupts are
 * masked.
 *
 * Handler stack frame (temporary, on SP_EL1):
 *   - X0-X19, X29, X30 (callee-clobbered GPRs for the C call)
 *   - ELR_EL1, SPSR_EL1
 *   - old interrupt nesting count and the address of the nesting variable
 *
 * Flow:
 *   1. Save caller-clobbered state and ELR/SPSR on SP_EL1.
 *   2. Increment ullPortInterruptNesting and remember the old value.
 *   3. Call exception_irq(), which acknowledges via GICC_IAR, dispatches the
 *      device handler, and completes via GICC_EOIR.
 *   4. Restore the nesting count.  If the old value was non-zero (nested
 *      IRQ), skip all context-switch logic and return directly.
 *   5. For the outermost IRQ, check ullPortYieldRequired.  If zero, unwind
 *      the handler frame and ERET back to the interrupted context.
 *   6. If a switch is requested, clear the request flag, restore the
 *      interrupted GPR/ELR/SPSR state from the handler frame, then use
 *      SAVE_CONTEXT to capture the full task context, call sched_reschedule_now(),
 *      and RESTORE_CONTEXT into the next task.
 *
 * Interrupts remain masked throughout; ERET restores the target PSTATE from
 * SPSR_EL1, including the target task's DAIF mask.
 *****************************************************************************/
.align 8
.type IRQInterruptHandler, %function
IRQInterruptHandler:
    /* Save caller-clobbered GPRs that the C handler may overwrite. */
    STP     X0, X1, [SP, #-0x10]!
    STP     X2, X3, [SP, #-0x10]!
    STP     X4, X5, [SP, #-0x10]!
    STP     X6, X7, [SP, #-0x10]!
    STP     X8, X9, [SP, #-0x10]!
    STP     X10, X11, [SP, #-0x10]!
    STP     X12, X13, [SP, #-0x10]!
    STP     X14, X15, [SP, #-0x10]!
    STP     X16, X17, [SP, #-0x10]!
    STP     X18, X19, [SP, #-0x10]!
    STP     X29, X30, [SP, #-0x10]!

    /* Save exception return state so the interrupted context can be resumed. */
    MRS     X2, ELR_EL1
    MRS     X3, SPSR_EL1
    STP     X2, X3, [SP, #-0x10]!

    /*
     * Increment ullPortInterruptNesting.  Save both the old count and the
     * variable address so the same address can be used to restore it.
     */
    LDR     X5, ullPortInterruptNestingConst
    LDR     X1, [X5]
    ADD     X6, X1, #1
    STR     X6, [X5]
    STP     X1, X5, [SP, #-0x10]!

    /* Interrupts are masked; call the C dispatcher. */
    BL      exception_irq

    /* Restore the previous nesting count and check for a nested IRQ exit. */
    LDP     X1, X5, [SP], #0x10
    STR     X1, [X5]
    CMP     X1, #0
    B.NE    Exit_IRQ_No_Context_Switch

    /* Outermost IRQ: check whether the scheduler requested a switch. */
    LDR     X0, ullPortYieldRequiredConst
    LDR     X1, [X0]
    CMP     X1, #0
    B.EQ    Exit_IRQ_No_Context_Switch

    /* Consume the yield request. */
    MOV     X2, #0
    STR     X2, [X0]

    /*
     * Reform the interrupted context from the temporary handler frame so
     * SAVE_CONTEXT (which reads live ELR/SPSR/GPRs) saves the original task
     * state rather than the C handler's clobbered registers.
     */
    LDP     X4, X5, [SP], #0x10       /* X4 = ELR, X5 = SPSR. */
    MSR     SPSR_EL1, X5
    MSR     ELR_EL1, X4

    LDP     X29, X30, [SP], #0x10
    LDP     X18, X19, [SP], #0x10
    LDP     X16, X17, [SP], #0x10
    LDP     X14, X15, [SP], #0x10
    LDP     X12, X13, [SP], #0x10
    LDP     X10, X11, [SP], #0x10
    LDP     X8, X9, [SP], #0x10
    LDP     X6, X7, [SP], #0x10
    LDP     X4, X5, [SP], #0x10
    LDP     X2, X3, [SP], #0x10
    LDP     X0, X1, [SP], #0x10

    /*
     * SP_EL1 now points at its handler-entry value.  Save the interrupted
     * task on SP_EL0, select the next task, and resume it.
     */
    SAVE_CONTEXT
    BL      sched_reschedule_now
    RESTORE_CONTEXT

/*
 * IRQ exit without a context switch: restore ELR/SPSR and caller-clobbered
 * GPRs from the handler stack and return to the interrupted context.
 */
Exit_IRQ_No_Context_Switch:
    LDP     X4, X5, [SP], #0x10       /* X4 = ELR, X5 = SPSR. */
    MSR     SPSR_EL1, X5
    MSR     ELR_EL1, X4

    LDP     X29, X30, [SP], #0x10
    LDP     X18, X19, [SP], #0x10
    LDP     X16, X17, [SP], #0x10
    LDP     X14, X15, [SP], #0x10
    LDP     X12, X13, [SP], #0x10
    LDP     X10, X11, [SP], #0x10
    LDP     X8, X9, [SP], #0x10
    LDP     X6, X7, [SP], #0x10
    LDP     X4, X5, [SP], #0x10
    LDP     X2, X3, [SP], #0x10
    LDP     X0, X1, [SP], #0x10

    ERET


/*
 * Literal pool holding 64-bit addresses of C globals used by the port.
 * Loading through these constants avoids assuming PC-relative reachability
 * of C symbols and keeps the assembly position-independent-friendly.
 */
.align 8
g_pRunningTaskConst:          .dword g_pRunningTask
ullCriticalNestingConst:      .dword ullCriticalNesting
ullPortInterruptNestingConst: .dword ullPortInterruptNesting
ullPortYieldRequiredConst:    .dword ullPortYieldRequired
ullPortTaskHasFPUContextConst: .dword ullPortTaskHasFPUContext

.end
