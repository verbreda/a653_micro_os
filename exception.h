#if !defined(_EXCEPTION_H)
#define _EXCEPTION_H 


void IRQInterrupt(void);
void FIQInterrupt(void);
void SynchronousInterrupt(void);
void SErrorInterrupt(void);


/*
 * IRQ
 */
#define IRQ_FOUND          (0)
#define IRQ_NOT_FOUND      (1)

#if !defined(ASM_FILE)
#include <stdint.h>

#endif /* !ASM_FILE */
#endif /* _EXCEPTION_H */
