/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#ifndef TIMELINE_SCHEDULER_H
#define TIMELINE_SCHEDULER_H

#include <stdbool.h>
#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"

typedef enum {
    TASK_TYPE_HARD_RT,
    TASK_TYPE_SOFT_RT
} TaskType_t;

typedef enum {
    TASK_STATE_IDLE,
    TASK_STATE_RUNNING,
    TASK_STATE_COMPLETED,
    TASK_STATE_TERMINATED
} TaskState_t;

typedef struct {
    const char *pcTaskName;
    TaskFunction_t pxTaskCode;
    TaskType_t xTaskType;
    uint32_t ulStartMs;
    uint32_t ulEndMs;
    uint32_t ulSubframeId;
    uint32_t ulStackSize;
    void *pvParameters;
} TimelineTaskConfig_t;

typedef struct {
    uint32_t ulMajorFrameMs;
    uint32_t ulNumSubframes;
    const TimelineTaskConfig_t *pxTaskConfigs;
    uint32_t ulNumTasks;
} TimelineSchedulerConfig_t;

typedef struct {
    uint32_t ulMajorFrames;
    uint32_t ulHRTActivations;
    uint32_t ulSRTActivations;
    uint32_t ulDeadlineMisses;
    uint32_t ulIdleTicks;
    uint32_t ulSchedulerTicks;
    uint32_t ulMaxReleaseJitterTicks;
    uint32_t ulMaxOverheadPermille;
} TimelineSchedulerStats_t;

BaseType_t xTimelineSchedulerInit(const TimelineSchedulerConfig_t *pxConfig);
BaseType_t xTimelineSchedulerValidateConfig(const TimelineSchedulerConfig_t *pxConfig);
void vTimelineSchedulerStop(void);
TaskState_t xTimelineSchedulerGetTaskState(const char *pcTaskName);
BaseType_t xTimelineSchedulerGetStats(TimelineSchedulerStats_t *pxStats);

#endif
