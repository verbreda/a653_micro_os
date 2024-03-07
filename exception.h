#if !defined(_EXCEPTION_H)
#define _EXCEPTION_H 

#ifdef __cplusplus
extern "C" {
#endif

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

#ifdef __cplusplus
}
#endif

#endif /* !ASM_FILE */
#endif /* _EXCEPTION_H */
