#include <sys/types.h>
#include "init.h"


void __libc_init_array (void)
{
  size_t count;
  size_t i;

  count = __preinit_array_end - __preinit_array_start;
  for (i = 0; i < count; i++)
    __preinit_array_start[i] ();

#ifdef HAVE_INIT_FINI
    _init ();
#endif

//   count = __init_array_end - __init_array_start;
//   for (i = 0; i < count; i++)
//     __init_array_start[i] ();
}
