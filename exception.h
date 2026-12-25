#if !defined(_EXCEPTION_H)
#define _EXCEPTION_H

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Top-level IRQ exception handler.
 *
 * Acknowledges the pending interrupt from the GIC, dispatches it to the
 * appropriate device handler, and completes it with an EOI.
 */
void IRQInterrupt(void);

/**
 * @brief Top-level FIQ exception handler.
 *
 * Prints a diagnostic message and halts the CPU.
 */
void FIQInterrupt(void);

/**
 * @brief Top-level synchronous exception handler.
 *
 * Prints a diagnostic message and halts the CPU.
 */
void SynchronousInterrupt(void);

/**
 * @brief Top-level SError exception handler.
 *
 * Prints a diagnostic message and halts the CPU.
 */
void SErrorInterrupt(void);

/*
 * IRQ
 */
#define IRQ_FOUND (0)
#define IRQ_NOT_FOUND (1)

#if !defined(ASM_FILE)
#include <stdint.h>

#ifdef __cplusplus
}
#endif

#endif /* !ASM_FILE */
#endif /* _EXCEPTION_H */
