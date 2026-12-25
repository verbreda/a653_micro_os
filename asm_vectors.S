.section .vectors, "a"
.align 11
.global _vector_table

_vector_table:
    /* --- Current EL with SP0 (tasks run here in EL1t) --- */
    .align 7
    b       SWIInterruptHandler    /* Synchronous (SVC / yield) */
    .align 7
    b       IRQInterruptHandler
    .align 7
    b       FIQInterrupt
    .align 7
    b       SErrorInterrupt

    /* --- Current EL with SPx (EL1h / handler stack) --- */
    .align 7
    b       SWIInterruptHandler
    .align 7
    b       IRQInterruptHandler
    .align 7
    b       FIQInterrupt
    .align 7
    b       SErrorInterrupt

    /* --- Lower EL (AArch64) --- */
    .align 7
    b       SynchronousInterrupt
    .align 7
    b       IRQInterruptHandler
    .align 7
    b       FIQInterrupt
    .align 7
    b       SErrorInterrupt

    /* --- Lower EL (AArch32) --- */
    .align 7
    b       SynchronousInterrupt
    .align 7
    b       IRQInterruptHandler
    .align 7
    b       FIQInterrupt
    .align 7
    b       SErrorInterrupt

.end
