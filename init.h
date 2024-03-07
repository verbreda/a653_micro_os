#ifndef _INIT_H
#define _INIT_H

#ifdef __cplusplus
    extern "C" {
#endif

void __libc_init_array (void);


/* These magic symbols are provided by the linker.  */
extern void (*__preinit_array_start []) (void) __attribute__((weak));
extern void (*__preinit_array_end []) (void) __attribute__((weak));
extern void (*__init_array_start []) (void) __attribute__((weak));
extern void (*__init_array_end []) (void) __attribute__((weak));

#ifdef _HAVE_INIT_FINI
extern void _init (void);
#endif

#ifdef __cplusplus
    }
#endif


#endif
