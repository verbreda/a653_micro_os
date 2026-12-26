/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#if !defined(_UART_H)
#define _UART_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Save DAIF state and disable IRQs for atomic console output.
 * @return Previous DAIF register value.
 */
uint64_t uart_lock(void);

/**
 * @brief Restore IRQ masking state saved by uart_lock().
 * @param state Value returned by the matching uart_lock() call.
 */
void uart_unlock(uint64_t state);

/**
 * @brief Write bytes to the UART for stdout/stderr file descriptors.
 * @param file File descriptor (1 for stdout, 2 for stderr).
 * @param ptr Buffer containing the data to write.
 * @param len Number of bytes to write.
 * @return Number of bytes reported as written (len).
 */
int _write(int file, const char *ptr, int len);

/**
 * @brief Output a single character (printf backend hook).
 * @param c Character to transmit.
 */
void _putchar(char c);

/**
 * @brief Read a received character from UART0 without blocking.
 * @param c Destination for the received character.
 * @return true if a character was read, false if the receive FIFO is empty.
 */
bool uart_try_getc(char *c);

/**
 * @brief Transmit a single character on UART0, waiting until it is ready.
 * @param c Character to transmit.
 */
void uart_putc(const char c);

/**
 * @brief Transmit a 64-bit value as a hexadecimal string on UART0.
 * @param n Value to print in the form 0xXXXXXXXXXXXXXXXX.
 */
void uart_puthex(uint64_t n);

/**
 * @brief Transmit a null-terminated string on UART0.
 * @param s String to transmit.
 */
void uart_puts(const char *s);

#ifdef __cplusplus
}
#endif

#endif /*  _UART_H   */
