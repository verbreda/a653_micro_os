.text

/* Variables and functions. */

.extern pxCurrentTCB
.extern SwitchContext
.extern IRQInterrupt
.extern ullPortInterruptNesting
//.extern ullCriticalNesting
.extern ullPortYieldRequired
.extern StartScheduler

.global IRQInterruptHandler
.global SWIInterruptHandler
.global StartScheduler


.macro SAVE_CONTEXT
    /* Switch to use the EL0 stack pointer. */
    MSR     SPSEL, #1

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

    // /* Save the critical section nesting depth. */
    // LDR     X0, ullCriticalNestingConst
    // LDR     X3, [X0]

    /* Store the critical nesting count */
    //STP     XZR, XZR, [SP, #-0x10]!

    LDR     X0, pxCurrentTCBConst
    LDR     X1, [X0]

    MOV     X0, SP   /* Move SP into X0 for saving. */
    STR     X0, [X1]

    /* Switch to use the ELx stack pointer. */
    MSR     SPSEL, #1

    .endm

; /**********************************************************************/

.macro RESTORE_CONTEXT
    DSB     SY
    ISB     SY

    /* Switch to use the EL1 stack pointer. */
    MSR     SPSEL, #1

    /* Set the SP to point to the stack of the task being restored. */
    LDR     X0, pxCurrentTCBConst
    LDR     X1, [X0]
    LDR     X0, [X1]
    MOV     SP, X0

    LDP     X0, X1, [SP], #0x10  /* ELR and SPSR */
    /* Restore the SPSR. */
    MSR     SPSR_EL1, X1
    /* Restore the ELR. */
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

    /* Switch to use the ELx stack pointer.  _RB_ Might not be required. */
    MSR     SPSEL, #1

    ERET

    .endm


.align 8
.type Yield, %function
Yield:
    SAVE_CONTEXT
    BL SwitchContext
    RESTORE_CONTEXT

/******************************************************************************
 * SWIInterruptHandler handler is used to perform a context switch.
 *****************************************************************************/
.align 8
.type SWIInterruptHandler, %function
SWIInterruptHandler:
    /* Save the context of the current task and select a new task to run. */
    SAVE_CONTEXT
    MRS     X0, ESR_EL1
    LSR     X1, X0, #26

    CMP     X1, #0x15   /* 0x15 = SVC instruction. */

    B.NE    Abort
    BL      SwitchContext

    RESTORE_CONTEXT

Abort:
    /* Full ESR is in X0, exception class code is in X1. */
    B       .

.align 8
.type StartScheduler, %function
StartScheduler:

    DSB     SY
    ISB     SY

    /* Start the first task. */
    RESTORE_CONTEXT


/******************************************************************************
 * IRQInterruptHandler handles IRQ entry and exit.
 *****************************************************************************/
.align 8
.type IRQInterruptHandler, %function
IRQInterruptHandler:
    /* Save volatile registers. */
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

    /* Save the SPSR and ELR. */

    MRS     X2, ELR_EL1
    MRS     X3, SPSR_EL1
    STP     X2, X3, [SP, #-0x10]!

    /* Disable interrupts. */
    MSR     DAIFSET, #2

    /* Call the C handler. */
    BL IRQInterrupt

    MSR DAIFCLR, #2

    DSB     SY
    ISB     SY

    /* Is a context switch required? */
    LDR     X0, ullPortYieldRequiredConst
    LDR     X1, [X0]
    CMP     X1, #0
    B.EQ    Exit_IRQ_No_Context_Switch

    /* Reset ullPortYieldRequired to 0. */
    MOV     X2, #0
    STR     X2, [X0]

    /* Restore volatile registers. */
    LDP     X4, X5, [SP], #0x10  /* SPSR and ELR. */

    MSR     SPSR_EL1, X5
    MSR     ELR_EL1, X4

    DSB     SY
    ISB     SY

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

    /* Save the context of the current task and select a new task to run. */
    SAVE_CONTEXT
    BL SwitchContext
    RESTORE_CONTEXT

Exit_IRQ_No_Context_Switch:
    /* Restore volatile registers. */
    LDP     X4, X5, [SP], #0x10  /* SPSR and ELR. */

    MSR     SPSR_EL1, X5
    MSR     ELR_EL1, X4

    DSB     SY
    ISB     SY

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
pxCurrentTCBConst: .dword pxCurrentTCB
ullPortInterruptNestingConst: .dword ullPortInterruptNesting
ullPortYieldRequiredConst: .dword ullPortYieldRequired

.end
