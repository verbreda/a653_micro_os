/* ==========================================================================
 * INCLUDES
 * ========================================================================== */
#include <stdint.h>
#include "aarch64.h"
#include "board.h"
#include "gic.h"
#include "timer.h"
#include "task.h"
#include "sched.h"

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
    g_tickCount++;

    if (g_tickHandler != 0)
    {
        g_tickHandler();
    }

    /* Request a reschedule for time slicing or if a sleeping task is due. */
    if (((g_tickCount % 100ULL) == 0ULL) || (SchedCheckBlockedTasks() > 0))
    {
        RescheduleRequest();
    }

    /* Advance the compare value from the previous deadline to avoid drift. */
    uint64_t nextCompare = raw_read_cntv_cval_el0() + g_timerPeriod;
    raw_write_cntv_cval_el0(nextCompare);
}

void TimerStart(void)
{
    gic_initialize();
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
    uint64_t expireMS = GetTimeMS() + ((uint64_t)s * 1000ULL);
    SchedSleepUntil(expireMS);
}

void msleep(uint32_t ms)
{
    uint64_t expireMS = GetTimeMS() + (uint64_t)ms;
    SchedSleepUntil(expireMS);
}

uint64_t GetTicks(void)
{
    return g_tickCount;
}

uint64_t GetTimeMS(void)
{
    return (g_tickCount * 1000ULL) / (uint64_t)configTICK_RATE_HZ;
}
