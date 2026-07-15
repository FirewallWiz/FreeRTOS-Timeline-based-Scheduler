/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#include "timeline_scheduler.h"
#include "task_management.h"
#include "time_base.h"
#include "uart.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

static TimelineSchedulerConfig_t xGlobalConfig;
static TaskContext_t *pxTaskContexts = NULL;
static TaskHandle_t xSchedulerTaskHandle = NULL;
static bool bSchedulerRunning = false;
static TimelineSchedulerStats_t xSchedulerStats;

static bool prvHasActiveHRTTask(void)
{
    if (pxTaskContexts == NULL) {
        return false;
    }

    for (uint32_t i = 0U; i < xGlobalConfig.ulNumTasks; i++) {
        TaskContext_t *pxContext = &pxTaskContexts[i];

        if ((pxContext->xConfig.xTaskType == TASK_TYPE_HARD_RT) &&
            ((xTaskManagementGetState(pxContext) == TASK_STATE_RUNNING) ||
             (pxContext->xTaskHandle != NULL))) {
            return true;
        }
    }

    return false;
}

static bool prvHasActiveSRTTask(void)
{
    if (pxTaskContexts == NULL) {
        return false;
    }

    for (uint32_t i = 0U; i < xGlobalConfig.ulNumTasks; i++) {
        TaskContext_t *pxContext = &pxTaskContexts[i];

        if ((pxContext->xConfig.xTaskType == TASK_TYPE_SOFT_RT) &&
            ((xTaskManagementGetState(pxContext) == TASK_STATE_RUNNING) ||
             (pxContext->xTaskHandle != NULL))) {
            return true;
        }
    }

    return false;
}

static bool prvIsInsideConfiguredSubframe(const TimelineTaskConfig_t *pxConfig,
                                          uint32_t ulSubframeLengthMs)
{
    /* Subframe ids are zero-based. */
    uint32_t ulSubframeStartMs = pxConfig->ulSubframeId * ulSubframeLengthMs;
    uint32_t ulSubframeEndMs = ulSubframeStartMs + ulSubframeLengthMs;

    return (pxConfig->ulStartMs >= ulSubframeStartMs) &&
           (pxConfig->ulEndMs <= ulSubframeEndMs);
}

static bool prvHRTTasksOverlap(const TimelineTaskConfig_t *pxFirst,
                               const TimelineTaskConfig_t *pxSecond)
{
    /* Overlapping HRT slots are rejected at configuration time. */
    if ((pxFirst->xTaskType != TASK_TYPE_HARD_RT) ||
        (pxSecond->xTaskType != TASK_TYPE_HARD_RT)) {
        return false;
    }

    if (pxFirst->ulSubframeId != pxSecond->ulSubframeId) {
        return false;
    }

    return (pxFirst->ulStartMs < pxSecond->ulEndMs) &&
           (pxSecond->ulStartMs < pxFirst->ulEndMs);
}

static void prvUpdateReleaseJitter(uint32_t ulCurrentTimeMs,
                                   uint32_t ulExpectedStartMs)
{
    /* Jitter is tracked for HRT releases only. */
    uint32_t ulJitterTicks = ulCurrentTimeMs - ulExpectedStartMs;

    if (ulJitterTicks > xSchedulerStats.ulMaxReleaseJitterTicks) {
        xSchedulerStats.ulMaxReleaseJitterTicks = ulJitterTicks;
    }
}

static void prvUpdateOverhead(void)
{
    /* Lightweight QEMU metric: events per scheduler tick. */
    uint32_t ulOverheadEvents = xSchedulerStats.ulHRTActivations +
                                 xSchedulerStats.ulSRTActivations +
                                 xSchedulerStats.ulDeadlineMisses +
                                 1U; /* 1 event for the frame reset itself */

    if (xSchedulerStats.ulSchedulerTicks > 0U) {
        uint32_t ulPermille = (ulOverheadEvents * 1000U) /
                              xSchedulerStats.ulSchedulerTicks;

        if (ulPermille > xSchedulerStats.ulMaxOverheadPermille) {
            xSchedulerStats.ulMaxOverheadPermille = ulPermille;
        }
    }
}

static void prvTraceFrameStats(void)
{
    taskENTER_CRITICAL();
    UART_printf("[TRACE] frame=");
    UART_printf_ull(xSchedulerStats.ulMajorFrames);
    UART_printf(" idle_ticks=");
    UART_printf_ull(xSchedulerStats.ulIdleTicks);
    UART_printf(" deadline_misses=");
    UART_printf_ull(xSchedulerStats.ulDeadlineMisses);
    UART_printf(" max_jitter_ticks=");
    UART_printf_ull(xSchedulerStats.ulMaxReleaseJitterTicks);
    UART_printf(" max_overhead_permille=");
    UART_printf_ull(xSchedulerStats.ulMaxOverheadPermille);
    UART_printf("\n");
    taskEXIT_CRITICAL();
}

static void prvTimelineSchedulerTask(void *pvParameters)
{
    (void) pvParameters;

    uint32_t ulLastTimeMs = UINT32_MAX;

    vTimeBaseInit(1U);
    vTimeBaseSetMajorFrameMs(xGlobalConfig.ulMajorFrameMs);

    while (bSchedulerRunning) {
        uint32_t ulCurrentTimeMs = ulTimeBaseGetCurrentMs();
        bool bTaskActivated = false;

        xSchedulerStats.ulSchedulerTicks++;

        /* A smaller frame time means the major frame wrapped. */
        if ((ulLastTimeMs != UINT32_MAX) && (ulCurrentTimeMs < ulLastTimeMs)) {
            xSchedulerStats.ulMajorFrames++;
            prvUpdateOverhead();
            prvTraceFrameStats();
            
            /* Reset per-frame metrics so they don't accumulate forever */
            xSchedulerStats.ulIdleTicks = 0;
            xSchedulerStats.ulDeadlineMisses = 0;
            xSchedulerStats.ulMaxReleaseJitterTicks = 0;
            xSchedulerStats.ulMaxOverheadPermille = 0;
            xSchedulerStats.ulHRTActivations = 0;
            xSchedulerStats.ulSRTActivations = 0;
            xSchedulerStats.ulSchedulerTicks = 0;

            vTaskManagementResetAllTasks(pxTaskContexts, xGlobalConfig.ulNumTasks);
        }

        for (uint32_t i = 0U; i < xGlobalConfig.ulNumTasks; i++) {
            TaskContext_t *pxContext = &pxTaskContexts[i];
            const TimelineTaskConfig_t *pxConfig = &pxContext->xConfig;

            if (pxConfig->xTaskType != TASK_TYPE_HARD_RT) {
                continue;
            }

            if ((xTaskManagementGetState(pxContext) == TASK_STATE_IDLE) &&
                (pxContext->xTaskHandle == NULL) &&
                (ulCurrentTimeMs >= pxConfig->ulStartMs) &&
                (ulCurrentTimeMs < pxConfig->ulEndMs)) {
                prvUpdateReleaseJitter(ulCurrentTimeMs, pxConfig->ulStartMs);
                (void) xTaskManagementCreateTask(pxConfig, pxContext);
                xSchedulerStats.ulHRTActivations++;
                bTaskActivated = true;
            }

            if ((xTaskManagementGetState(pxContext) == TASK_STATE_RUNNING) &&
                (ulCurrentTimeMs >= pxConfig->ulEndMs)) {
                vTaskManagementTerminateTask(pxContext);
                xSchedulerStats.ulDeadlineMisses++;
            }
        }

        if (!prvHasActiveHRTTask() && !prvHasActiveSRTTask()) {
            /* SRT tasks consume slack left by HRT tasks. */
            for (uint32_t i = 0U; i < xGlobalConfig.ulNumTasks; i++) {
                TaskContext_t *pxContext = &pxTaskContexts[i];
                const TimelineTaskConfig_t *pxConfig = &pxContext->xConfig;

                if (pxConfig->xTaskType != TASK_TYPE_SOFT_RT) {
                    continue;
                }

                if ((xTaskManagementGetState(pxContext) == TASK_STATE_IDLE) &&
                    (pxContext->xTaskHandle == NULL) &&
                    (ulCurrentTimeMs >= pxConfig->ulStartMs) &&
                    (ulCurrentTimeMs < pxConfig->ulEndMs)) {
                    (void) xTaskManagementCreateTask(pxConfig, pxContext);
                    xSchedulerStats.ulSRTActivations++;
                    bTaskActivated = true;
                    break;
                }
            }
        }

        if (!bTaskActivated && !prvHasActiveHRTTask() && !prvHasActiveSRTTask()) {
            xSchedulerStats.ulIdleTicks++;
        }

        ulLastTimeMs = ulCurrentTimeMs;
        vTaskDelay(pdMS_TO_TICKS(1U));
    }

    xSchedulerTaskHandle = NULL;
    vTaskDelete(NULL);
}

BaseType_t xTimelineSchedulerValidateConfig(const TimelineSchedulerConfig_t *pxConfig)
{
    if ((pxConfig == NULL) ||
        (pxConfig->pxTaskConfigs == NULL) ||
        (pxConfig->ulNumTasks == 0U) ||
        (pxConfig->ulMajorFrameMs == 0U) ||
        (pxConfig->ulNumSubframes == 0U) ||
        ((pxConfig->ulMajorFrameMs / pxConfig->ulNumSubframes) == 0U)) {
        return pdFAIL;
    }

    uint32_t ulSubframeLengthMs = pxConfig->ulMajorFrameMs / pxConfig->ulNumSubframes;

    /* Validate timing bounds before creating any FreeRTOS task. */
    for (uint32_t i = 0U; i < pxConfig->ulNumTasks; i++) {
        const TimelineTaskConfig_t *pxTaskConfig = &pxConfig->pxTaskConfigs[i];
        uint32_t ulSubframeStartMs;
        uint32_t ulSubframeEndMs;

        if ((pxTaskConfig->pcTaskName == NULL) ||
            (pxTaskConfig->pxTaskCode == NULL) ||
            (pxTaskConfig->ulStartMs >= pxTaskConfig->ulEndMs) ||
            (pxTaskConfig->ulEndMs > pxConfig->ulMajorFrameMs) ||
            (pxTaskConfig->ulSubframeId >= pxConfig->ulNumSubframes)) {
            return pdFAIL;
        }

        ulSubframeStartMs = pxTaskConfig->ulSubframeId * ulSubframeLengthMs;
        ulSubframeEndMs = ulSubframeStartMs + ulSubframeLengthMs;

        if ((pxTaskConfig->ulStartMs < ulSubframeStartMs) ||
            (pxTaskConfig->ulEndMs > ulSubframeEndMs) ||
            !prvIsInsideConfiguredSubframe(pxTaskConfig, ulSubframeLengthMs)) {
            return pdFAIL;
        }
    }

    for (uint32_t i = 0U; i < pxConfig->ulNumTasks; i++) {
        for (uint32_t j = i + 1U; j < pxConfig->ulNumTasks; j++) {
            if (prvHRTTasksOverlap(&pxConfig->pxTaskConfigs[i],
                                   &pxConfig->pxTaskConfigs[j])) {
                return pdFAIL;
            }
        }
    }

    return pdPASS;
}

BaseType_t xTimelineSchedulerInit(const TimelineSchedulerConfig_t *pxConfig)
{
    if ((pxTaskContexts != NULL) || bSchedulerRunning) {
        return pdFAIL;
    }

    if (xTimelineSchedulerValidateConfig(pxConfig) != pdPASS) {
        return pdFAIL;
    }

    memcpy(&xGlobalConfig, pxConfig, sizeof(TimelineSchedulerConfig_t));
    memset(&xSchedulerStats, 0, sizeof(TimelineSchedulerStats_t));

    /* Runtime state is recreated at each major frame. */
    pxTaskContexts = (TaskContext_t *) pvPortMalloc(pxConfig->ulNumTasks * sizeof(TaskContext_t));
    if (pxTaskContexts == NULL) {
        return pdFAIL;
    }

    memset(pxTaskContexts, 0, pxConfig->ulNumTasks * sizeof(TaskContext_t));

    for (uint32_t i = 0U; i < pxConfig->ulNumTasks; i++) {
        memcpy(&pxTaskContexts[i].xConfig,
               &pxConfig->pxTaskConfigs[i],
               sizeof(TimelineTaskConfig_t));
        pxTaskContexts[i].xTaskHandle = NULL;
        vTaskManagementSetState(&pxTaskContexts[i], TASK_STATE_IDLE);
        pxTaskContexts[i].ulActivationTimeMs = 0U;
    }

    bSchedulerRunning = true;

    BaseType_t xResult = xTaskCreate(prvTimelineSchedulerTask,
                                     "TimelineScheduler",
                                     configMINIMAL_STACK_SIZE * 2U,
                                     NULL,
                                     configMAX_PRIORITIES - 1U,
                                     &xSchedulerTaskHandle);

    if (xResult != pdPASS) {
        bSchedulerRunning = false;
        vPortFree(pxTaskContexts);
        pxTaskContexts = NULL;
        memset(&xGlobalConfig, 0, sizeof(TimelineSchedulerConfig_t));
    }

    return xResult;
}

void vTimelineSchedulerStop(void)
{
    bSchedulerRunning = false;

    if (xSchedulerTaskHandle != NULL) {
        vTaskDelete(xSchedulerTaskHandle);
        xSchedulerTaskHandle = NULL;
    }

    if (pxTaskContexts != NULL) {
        vTaskManagementResetAllTasks(pxTaskContexts, xGlobalConfig.ulNumTasks);
        vPortFree(pxTaskContexts);
        pxTaskContexts = NULL;
    }

    memset(&xGlobalConfig, 0, sizeof(TimelineSchedulerConfig_t));
}

TaskState_t xTimelineSchedulerGetTaskState(const char *pcTaskName)
{
    if ((pcTaskName == NULL) || (pxTaskContexts == NULL)) {
        return TASK_STATE_IDLE;
    }

    for (uint32_t i = 0U; i < xGlobalConfig.ulNumTasks; i++) {
        if ((pxTaskContexts[i].xConfig.pcTaskName != NULL) &&
            (strcmp(pxTaskContexts[i].xConfig.pcTaskName, pcTaskName) == 0)) {
            return xTaskManagementGetState(&pxTaskContexts[i]);
        }
    }

    return TASK_STATE_IDLE;
}

BaseType_t xTimelineSchedulerGetStats(TimelineSchedulerStats_t *pxStats)
{
    if (pxStats == NULL) {
        return pdFAIL;
    }

    taskENTER_CRITICAL();
    memcpy(pxStats, &xSchedulerStats, sizeof(TimelineSchedulerStats_t));
    taskEXIT_CRITICAL();

    return pdPASS;
}
