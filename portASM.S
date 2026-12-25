.text

/* Variables and functions. */
.extern g_pRunningTask
.extern RescheduleNow
.extern IRQInterrupt
.extern ullPortInterruptNesting
.extern ullCriticalNesting
.extern ullPortYieldRequired

.global IRQInterruptHandler
.global SWIInterruptHandler
.global StartFirstTask


.macro SAVE_CONTEXT
    /* Tasks execute in EL1t, so the task stack is SP_EL0. */
    MSR     SPSEL, #0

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

    MRS     X0, ELR_EL1
    MRS     X1, SPSR_EL1
    STP     X0, X1, [SP, #-0x10]!

    /* Save the per-task critical section nesting count. */
    LDR     X0, ullCriticalNestingConst
    LDR     X1, [X0]
    STP     XZR, X1, [SP, #-0x10]!

    /* Save FP/SIMD control and register state. */
    MRS     X0, FPCR
    MRS     X1, FPSR
    STP     X0, X1, [SP, #-0x10]!

    STP     Q0, Q1, [SP, #-0x20]!
    STP     Q2, Q3, [SP, #-0x20]!
    STP     Q4, Q5, [SP, #-0x20]!
    STP     Q6, Q7, [SP, #-0x20]!
    STP     Q8, Q9, [SP, #-0x20]!
    STP     Q10, Q11, [SP, #-0x20]!
    STP     Q12, Q13, [SP, #-0x20]!
    STP     Q14, Q15, [SP, #-0x20]!
    STP     Q16, Q17, [SP, #-0x20]!
    STP     Q18, Q19, [SP, #-0x20]!
    STP     Q20, Q21, [SP, #-0x20]!
    STP     Q22, Q23, [SP, #-0x20]!
    STP     Q24, Q25, [SP, #-0x20]!
    STP     Q26, Q27, [SP, #-0x20]!
    STP     Q28, Q29, [SP, #-0x20]!
    STP     Q30, Q31, [SP, #-0x20]!

    LDR     X0, g_pRunningTaskConst
    LDR     X1, [X0]

    MOV     X0, SP
    STR     X0, [X1]

    /* Switch back to the handler stack (SP_EL1). */
    MSR     SPSEL, #1
.endm


.macro RESTORE_CONTEXT
    DSB     SY
    ISB     SY

    MSR     SPSEL, #0

    LDR     X0, g_pRunningTaskConst
    LDR     X1, [X0]
    LDR     X0, [X1]
    MOV     SP, X0

    LDP     Q30, Q31, [SP], #0x20
    LDP     Q28, Q29, [SP], #0x20
    LDP     Q26, Q27, [SP], #0x20
    LDP     Q24, Q25, [SP], #0x20
    LDP     Q22, Q23, [SP], #0x20
    LDP     Q20, Q21, [SP], #0x20
    LDP     Q18, Q19, [SP], #0x20
    LDP     Q16, Q17, [SP], #0x20
    LDP     Q14, Q15, [SP], #0x20
    LDP     Q12, Q13, [SP], #0x20
    LDP     Q10, Q11, [SP], #0x20
    LDP     Q8, Q9, [SP], #0x20
    LDP     Q6, Q7, [SP], #0x20
    LDP     Q4, Q5, [SP], #0x20
    LDP     Q2, Q3, [SP], #0x20
    LDP     Q0, Q1, [SP], #0x20

    LDP     X0, X1, [SP], #0x10
    MSR     FPCR, X0
    MSR     FPSR, X1

    /* Restore the per-task critical nesting count. */
    LDP     X2, X3, [SP], #0x10
    LDR     X0, ullCriticalNestingConst
    STR     X3, [X0]

    LDP     X0, X1, [SP], #0x10  /* ELR and SPSR */
    MSR     SPSR_EL1, X1
    MSR     ELR_EL1, X0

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

    /* Switch back to the handler stack before exception return. */
    MSR     SPSEL, #1
    ERET
.endm


/******************************************************************************
 * SWIInterruptHandler is used to perform a context switch (SVC #0).
 *****************************************************************************/
.align 8
.type SWIInterruptHandler, %function
SWIInterruptHandler:
    SAVE_CONTEXT
    MRS     X0, ESR_EL1
    LSR     X1, X0, #26

    CMP     X1, #0x15   /* 0x15 = SVC instruction. */
    B.NE    Abort

    BL      RescheduleNow
    RESTORE_CONTEXT

Abort:
    B       .


.align 8
.type StartFirstTask, %function
StartFirstTask:
    DSB     SY
    ISB     SY
    RESTORE_CONTEXT


/******************************************************************************
 * IRQInterruptHandler handles IRQ entry and exit.
 *****************************************************************************/
.align 8
.type IRQInterruptHandler, %function
IRQInterruptHandler:
    /* Save volatile registers on the EL1 handler stack. */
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

    MRS     X2, ELR_EL1
    MRS     X3, SPSR_EL1
    STP     X2, X3, [SP, #-0x10]!

    /* Increment the interrupt nesting count. */
    LDR     X5, ullPortInterruptNestingConst
    LDR     X1, [X5]
    ADD     X6, X1, #1
    STR     X6, [X5]
    STP     X1, X5, [SP, #-0x10]!

    /* Interrupts remain masked during the C handler. */
    BL      IRQInterrupt

    /* Restore the nesting count and check whether this was a nested IRQ. */
    LDP     X1, X5, [SP], #0x10
    STR     X1, [X5]
    CMP     X1, #0
    B.NE    Exit_IRQ_No_Context_Switch

    /* Is a context switch required? */
    LDR     X0, ullPortYieldRequiredConst
    LDR     X1, [X0]
    CMP     X1, #0
    B.EQ    Exit_IRQ_No_Context_Switch

    MOV     X2, #0
    STR     X2, [X0]

    /* Restore task register/ELR/SPSR state before saving the full context. */
    LDP     X4, X5, [SP], #0x10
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

    SAVE_CONTEXT
    BL      RescheduleNow
    RESTORE_CONTEXT

Exit_IRQ_No_Context_Switch:
    LDP     X4, X5, [SP], #0x10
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


.align 8
g_pRunningTaskConst: .dword g_pRunningTask
ullCriticalNestingConst: .dword ullCriticalNesting
ullPortInterruptNestingConst: .dword ullPortInterruptNesting
ullPortYieldRequiredConst: .dword ullPortYieldRequired

.end
