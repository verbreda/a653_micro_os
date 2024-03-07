#ifndef _FINI_H
#define _FINI_H


#ifdef __cplusplus
    extern "C" {
#endif

//#ifdef _HAVE_INITFINI_ARRAY
extern void (*__fini_array_start []) (void) __attribute__((weak));
extern void (*__fini_array_end []) (void) __attribute__((weak));

#ifdef _HAVE_INIT_FINI
extern void _fini (void);
#endif

/* Run all the cleanup routines.  */
void __libc_fini_array(void);

void _exit(int n);

#ifdef __cplusplus
    }
#endif

#endif