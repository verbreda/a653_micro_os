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
void TickSetCallback(TickHandler_t callback)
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
    uint64_t now = raw_read_cntvct_el0();
    uint64_t previousCompare = raw_read_cntv_cval_el0();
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
        (SchedCheckBlockedTasks() > 0))
    {
        RescheduleRequest();
    }

    raw_write_cntv_cval_el0(nextCompare);
}

void TimerStart(void)
{
    disable_cntv();
    g_ticksPerSec = raw_read_cntfrq_el0();
    g_timerPeriod = (uint64_t)g_ticksPerSec / (uint64_t)configTICK_RATE_HZ;
    if (g_timerPeriod == 0)
    {
        g_timerPeriod = 1;
    }
    raw_write_cntv_cval_el0(raw_read_cntvct_el0() + g_timerPeriod);
    enable_cntv();

    /* Keep interrupts masked until the first task starts (ERET restores
     * the task's unmasked PSTATE). */
}

void sleep(uint32_t s)
{
    uint64_t wakeTimeTicks = GetTicks() + ((uint64_t)s * (uint64_t)CONFIG_TICK_RATE_HZ);
    SchedSleepUntilTicks(wakeTimeTicks);
}

void msleep(uint32_t ms)
{
    uint64_t ticks =
        (((uint64_t)ms * (uint64_t)CONFIG_TICK_RATE_HZ) + (uint64_t)(1000 - 1)) / (uint64_t)1000;
    if (ticks == 0ULL && ms > 0U)
    {
        ticks = 1ULL;
    }
    SchedSleepUntilTicks(GetTicks() + ticks);
}

uint64_t GetTicks(void)
{
    return g_tickCount;
}

uint64_t GetTimeMS(void)
{
    return (g_tickCount * 1000ULL) / (uint64_t)configTICK_RATE_HZ;
}
