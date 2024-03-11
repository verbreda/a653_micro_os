#include <stdint.h>
#include "aarch64.h"
#include "board.h"
#include "gic_v3.h"
#include "uart.h"
#include "timer.h"
#include "task.h"
#include "sched.h"

#define configTICK_RATE_HZ 1000
#define TICKS_PER_MS (configTICK_RATE_HZ/1000)

static uint32_t g_ticksPerSec=0;

static TickHandler_t g_tickHandler = 0;

static uint64_t g_elapsedTimeMS = 0;

void TickSetCallback(TickHandler_t callback)
{
    g_tickHandler = callback;
}

void timer_handler(void)
{
    DISABLE_INTERRUPTS();
	disable_cntv();
    g_ticksPerSec = raw_read_cntfrq_el0();
    gicd_clear_pending(TIMER_IRQ);
    g_elapsedTimeMS++;


    if(g_elapsedTimeMS % 100 == 0)
    {
        RescheduleRequest();
    }

    uint64_t ticksPerMS = g_ticksPerSec / configTICK_RATE_HZ;
    uint64_t cnt = raw_read_cntvct_el0();
	raw_write_cntv_cval_el0(cnt + ticksPerMS);

    enable_cntv();
    ENABLE_INTERRUPTS();
}


void TimerStart(void)
{
    gic_v3_initialize();
    disable_cntv();
	g_ticksPerSec = raw_read_cntfrq_el0();
	uint64_t ticksPerMS = g_ticksPerSec / configTICK_RATE_HZ;
	raw_write_cntv_cval_el0(raw_read_cntvct_el0() + ticksPerMS);
	enable_cntv();
	ENABLE_INTERRUPTS();
}


void sleep(uint32_t s)
{
    uint64_t expireMS = GetTimeMS() + s * 1000;

    while(GetTimeMS() < expireMS)
    {
        wfi();
    }
}

void msleep(uint32_t ms)
{
    uint64_t expireMS = GetTimeMS() + ms;

    while(GetTimeMS() < expireMS)
    {
        wfi();
    }
}

uint64_t GetTicks(void)
{
    return g_elapsedTimeMS;
}

uint64_t GetTimeMS(void)
{
    return GetTicks() * TICKS_PER_MS;
}