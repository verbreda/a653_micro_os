/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include "aarch64.h"
#include "board.h"
#include "config.h"
#include "sched.h"
#include "task.h"
#include "timer.h"

/* ==========================================================================
 * VARIABLES
 * ========================================================================== */
static uint32_t g_ticksPerSec = 0;
static uint64_t g_timerPeriod = 0;
static TickHandler_t g_tickHandler = 0;
static volatile uint64_t g_tickCount = 0;

/* ==========================================================================
 * DEFINITIONS
 * ========================================================================== */
void timer_set_tick_callback(TickHandler_t callback)
{
    g_tickHandler = callback;
}

void timer_handler(void)
{
    /*
     * Clamp the next deadline relative to the current counter value. After a
     * long interrupt-masked region the previous compare value can be far in
     * the past; advancing by one period would trigger back-to-back interrupts
     * until the timer catches up.
     */
    uint64_t now = aarch64_get_cntvct_el0();
    uint64_t previousCompare = aarch64_get_cntv_cval_el0();
    uint64_t nextCompare = previousCompare + g_timerPeriod;
    uint64_t missedTicks = 0;

    if (nextCompare <= now)
    {
        uint64_t lateBy = now - previousCompare;
        missedTicks = lateBy / g_timerPeriod;
        if (missedTicks > 0ULL)
        {
            missedTicks--;
        }
        nextCompare = now + g_timerPeriod;
    }

    g_tickCount += 1ULL + missedTicks;

    if (g_tickHandler != 0)
    {
        g_tickHandler();
    }

    /* Request a reschedule for time slicing or if a sleeping task is due. */
    if (((g_tickCount % (uint64_t)CONFIG_TIME_SLICE_TICKS) == 0ULL) ||
        (sched_check_blocked_tasks() > 0))
    {
        sched_reschedule_request();
    }

    aarch64_set_cntv_cval_el0(nextCompare);
}

void timer_start(void)
{
    aarch64_disable_cntv();
    g_ticksPerSec = aarch64_get_cntfrq_el0();
    g_timerPeriod = (uint64_t)g_ticksPerSec / (uint64_t)configTICK_RATE_HZ;
    if (g_timerPeriod == 0)
    {
        g_timerPeriod = 1;
    }
    aarch64_set_cntv_cval_el0(aarch64_get_cntvct_el0() + g_timerPeriod);
    aarch64_enable_cntv();

    /* Keep interrupts masked until the first task starts (ERET restores
     * the task's unmasked PSTATE). */
}

void timer_sleep(uint32_t s)
{
    uint64_t wakeTimeTicks = timer_get_ticks() + ((uint64_t)s * (uint64_t)CONFIG_TICK_RATE_HZ);
    sched_sleep_until_ticks(wakeTimeTicks);
}

void timer_msleep(uint32_t ms)
{
    uint64_t ticks =
        (((uint64_t)ms * (uint64_t)CONFIG_TICK_RATE_HZ) + (uint64_t)(1000 - 1)) / (uint64_t)1000;
    if (ticks == 0ULL && ms > 0U)
    {
        ticks = 1ULL;
    }
    sched_sleep_until_ticks(timer_get_ticks() + ticks);
}

uint64_t timer_get_ticks(void)
{
    return g_tickCount;
}

uint64_t timer_get_time_ms(void)
{
    return (g_tickCount * 1000ULL) / (uint64_t)configTICK_RATE_HZ;
}
