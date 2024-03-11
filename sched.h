#ifndef SCHED_H
#define SCHED_H

#ifdef __cplusplus
    extern "C" {
#endif

#include <inttypes.h>
#include "task.h"

extern void StartFirstTask(void);

void SchedulerStart(void);

void RescheduleRequest(void);

void RescheduleNow(void);

void SchedShow(void);

void SchedulerAddTask(struct TCB_s *pTask);
void SchedulerAddReadyTask(struct TCB_s *pTask);

#ifdef __cplusplus
    }
#endif

#endif