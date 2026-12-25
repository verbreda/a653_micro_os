#ifndef SCHED_H
#define SCHED_H

#ifdef __cplusplus
    extern "C" {
#endif

#include <inttypes.h>
#include "task.h"


void SchedulerInit(void);

extern void StartFirstTask(void);

void SchedulerStart(void);

void RescheduleRequest(void);

void RescheduleNow(void);

void SchedYield(void);

int SchedCheckBlockedTasks(void);

void SchedShow(void);

void SchedulerAddTask(struct TCB_s *pTask);

void SchedSleepUntil(uint64_t wakeTimeMS);

#ifdef __cplusplus
    }
#endif

#endif