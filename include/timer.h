/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

#if !defined(_TIMER_H)
#define _TIMER_H

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* ==========================================================================
 * TYPES
 * ========================================================================== */
/**
 * @brief Callback type invoked from the timer tick handler.
 */
typedef void (*TickHandler_t)(void);

/* ==========================================================================
 * PROTOTYPES
 * ========================================================================== */
/**
 * @brief Start the periodic architected virtual timer.
 *
 * Requires platform_init() to have initialized the interrupt controller.
 * Programs CNTV_CVAL_EL0 for the configured tick rate and leaves CPU
 * interrupts masked; the first task starts with them unmasked.
 */
void timer_start(void);

/**
 * @brief Register a callback to be invoked on every timer tick.
 * @param callback Function to call from the tick handler, or NULL to disable.
 */
void timer_set_tick_callback(TickHandler_t callback);

/**
 * @brief Block the current task for a number of seconds.
 * @param s Number of seconds to sleep.
 */
void timer_sleep(uint32_t s);

/**
 * @brief Block the current task for a number of milliseconds.
 * @param ms Number of milliseconds to sleep.
 */
void timer_msleep(uint32_t ms);

/**
 * @brief Handle a timer interrupt tick.
 *
 * Increments the tick count, invokes the registered callback, checks for
 * expired blocked tasks, and programs the next timer compare value.
 */
void timer_handler(void);

/**
 * @brief Get the number of timer ticks elapsed since startup.
 * @return Tick count.
 */
uint64_t timer_get_ticks(void);

/**
 * @brief Get the elapsed time in milliseconds since the timer started.
 * @return Elapsed time in milliseconds.
 */
uint64_t timer_get_time_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* _TIMER_H  */
