#if !defined(_UART_H)
#define  _UART_H 

#ifdef __cplusplus
extern "C" {
#endif


#include <stdint.h>


int _write(int file, const char *ptr, int len);
void _putchar(char c);

void uart_putc(const char c);
void uart_puthex(uint64_t n);
void uart_puts(const char *s);

#ifdef __cplusplus
}
#endif


#endif  /*  _UART_H   */
