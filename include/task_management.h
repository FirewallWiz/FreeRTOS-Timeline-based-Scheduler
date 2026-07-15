/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#ifndef TASK_MANAGEMENT_H
#define TASK_MANAGEMENT_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "timeline_scheduler.h"

/* Scheduler > HRT > SRT > idle. */
#define TASK_MGMT_HRT_PRIORITY    (configMAX_PRIORITIES - 2U)
#define TASK_MGMT_SRT_PRIORITY    (tskIDLE_PRIORITY + 1U)

typedef struct {
    TimelineTaskConfig_t xConfig;
    TaskHandle_t xTaskHandle;
    volatile TaskState_t xState;
    uint32_t ulActivationTimeMs;
} TaskContext_t;

BaseType_t xTaskManagementCreateTask(const TimelineTaskConfig_t *pxConfig,
                                     TaskContext_t *pxContext);
void vTaskManagementDestroyTask(TaskContext_t *pxContext);
void vTaskManagementResetAllTasks(TaskContext_t *pxTaskContexts,
                                  uint32_t ulNumTasks);
void vTaskManagementTerminateTask(TaskContext_t *pxContext);
TaskState_t xTaskManagementGetState(const TaskContext_t *pxContext);
void vTaskManagementSetState(TaskContext_t *pxContext, TaskState_t xState);

#endif
