#ifndef PANIC_H
#define PANIC_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include "config.h"

/* ==========================================================================
 * MACROS
 * ========================================================================== */
/**
 * @brief Assert a runtime condition, invoking panic() on failure.
 * @param condition Expression that must be non-zero.
 * @param message Human-readable failure description.
 */
#if CONFIG_ENABLE_ASSERTIONS
#define KERNEL_ASSERT(condition, message)                                                          \
    do                                                                                             \
    {                                                                                              \
        if (!(condition))                                                                          \
        {                                                                                          \
            panic("assertion failed: %s (%s:%d): %s", #condition, __FILE__, __LINE__, message);    \
        }                                                                                          \
    } while (0)
#else
#define KERNEL_ASSERT(condition, message) ((void)0)
#endif

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Halt the CPU permanently in a low-power wait loop.
 *
 * Disables further execution by continuously executing WFI. This function
 * does not return.
 */
void halt(void) __attribute__((noreturn));

/**
 * @brief Report a fatal kernel error and halt the CPU.
 *
 * Masks interrupts, prints a formatted diagnostic message to the console,
 * and enters halt(). This function does not return.
 * @param format printf-style format string followed by its arguments.
 */
void panic(const char *format, ...) __attribute__((noreturn, format(printf, 1, 2)));

#endif /* PANIC_H */
