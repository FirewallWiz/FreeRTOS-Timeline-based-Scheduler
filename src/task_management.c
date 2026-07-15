/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#include "task_management.h"
#include "time_base.h"
#include "uart.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

static void prvLogTaskEvent(const char *pcTag,
                            const char *pcTaskName,
                            const char *pcEvent,
                            uint32_t ulFrameTimeMs,
                            uint32_t ulDeadlineMs)
{
    taskENTER_CRITICAL();
    UART_printf(pcTag);
    UART_printf(" ");
    UART_printf(pcTaskName);
    UART_printf(" ");
    UART_printf(pcEvent);
    UART_printf(" | frame_time=");
    UART_printf_ull(ulFrameTimeMs);
    UART_printf(" ms");

    if (ulDeadlineMs > 0U) {
        UART_printf(" | deadline=");
        UART_printf_ull(ulDeadlineMs);
        UART_printf(" ms");
    }

    UART_printf("\n");
    taskEXIT_CRITICAL();
}

static void prvLogManagementEvent(const char *pcEvent, uint32_t ulValue)
{
    taskENTER_CRITICAL();
    UART_printf("[MGT] ");
    UART_printf(pcEvent);

    if (ulValue > 0U) {
        UART_printf(" ");
        UART_printf_ull(ulValue);
    }

    UART_printf("\n");
    taskEXIT_CRITICAL();
}

TaskState_t xTaskManagementGetState(const TaskContext_t *pxContext)
{
    TaskState_t xState;

    if (pxContext == NULL) {
        return TASK_STATE_IDLE;
    }

    /* Scheduler and wrappers share task state. */
    taskENTER_CRITICAL();
    xState = pxContext->xState;
    taskEXIT_CRITICAL();

    return xState;
}

void vTaskManagementSetState(TaskContext_t *pxContext, TaskState_t xState)
{
    if (pxContext == NULL) {
        return;
    }

    taskENTER_CRITICAL();
    pxContext->xState = xState;
    taskEXIT_CRITICAL();
}

static void prvHRTTaskWrapper(void *pvParameters)
{
    TaskContext_t *pxCtx = (TaskContext_t *) pvParameters;

    vTaskManagementSetState(pxCtx, TASK_STATE_RUNNING);
    pxCtx->ulActivationTimeMs = ulTimeBaseGetCurrentMs();
    prvLogTaskEvent("[HRT]", pxCtx->xConfig.pcTaskName, "STARTED",
                    pxCtx->ulActivationTimeMs, pxCtx->xConfig.ulEndMs);

    pxCtx->xConfig.pxTaskCode(pxCtx->xConfig.pvParameters);

    if (xTaskManagementGetState(pxCtx) == TASK_STATE_RUNNING) {
        vTaskManagementSetState(pxCtx, TASK_STATE_COMPLETED);
        prvLogTaskEvent("[HRT]", pxCtx->xConfig.pcTaskName, "COMPLETED",
                        ulTimeBaseGetCurrentMs(), pxCtx->xConfig.ulEndMs);
    }

    pxCtx->xTaskHandle = NULL;
    vTaskDelete(NULL);
}

static void prvSRTTaskWrapper(void *pvParameters)
{
    TaskContext_t *pxCtx = (TaskContext_t *) pvParameters;

    vTaskManagementSetState(pxCtx, TASK_STATE_RUNNING);
    pxCtx->ulActivationTimeMs = ulTimeBaseGetCurrentMs();
    prvLogTaskEvent("[SRT]", pxCtx->xConfig.pcTaskName, "STARTED",
                    pxCtx->ulActivationTimeMs, 0U);

    pxCtx->xConfig.pxTaskCode(pxCtx->xConfig.pvParameters);

    if (xTaskManagementGetState(pxCtx) == TASK_STATE_RUNNING) {
        vTaskManagementSetState(pxCtx, TASK_STATE_COMPLETED);
        prvLogTaskEvent("[SRT]", pxCtx->xConfig.pcTaskName, "COMPLETED",
                        ulTimeBaseGetCurrentMs(), 0U);
    }

    pxCtx->xTaskHandle = NULL;
    vTaskDelete(NULL);
}

BaseType_t xTaskManagementCreateTask(const TimelineTaskConfig_t *pxConfig,
                                     TaskContext_t *pxContext)
{
    TaskFunction_t pxWrapper;
    UBaseType_t uxPriority;

    if ((pxConfig == NULL) || (pxContext == NULL)) {
        prvLogManagementEvent("xTaskManagementCreateTask: NULL parameter", 0U);
        return pdFAIL;
    }

    memcpy(&pxContext->xConfig, pxConfig, sizeof(TimelineTaskConfig_t));
    vTaskManagementSetState(pxContext, TASK_STATE_IDLE);
    pxContext->ulActivationTimeMs = 0U;

    if (pxConfig->xTaskType == TASK_TYPE_HARD_RT) {
        pxWrapper = prvHRTTaskWrapper;
        uxPriority = TASK_MGMT_HRT_PRIORITY;
    } else {
        pxWrapper = prvSRTTaskWrapper;
        uxPriority = TASK_MGMT_SRT_PRIORITY;
    }

    uint32_t ulStack = (pxConfig->ulStackSize > 0U)
                       ? pxConfig->ulStackSize
                       : (configMINIMAL_STACK_SIZE + 64U);

    BaseType_t xResult = xTaskCreate(pxWrapper,
                                     pxConfig->pcTaskName,
                                     (configSTACK_DEPTH_TYPE) ulStack,
                                     (void *) pxContext,
                                     uxPriority,
                                     &pxContext->xTaskHandle);

    if (xResult != pdPASS) {
        prvLogManagementEvent("xTaskManagementCreateTask: xTaskCreate FAILED", 0U);
        pxContext->xTaskHandle = NULL;
    }

    return xResult;
}

void vTaskManagementDestroyTask(TaskContext_t *pxContext)
{
    if (pxContext == NULL) {
        return;
    }

    if (pxContext->xTaskHandle != NULL) {
        vTaskDelete(pxContext->xTaskHandle);
        pxContext->xTaskHandle = NULL;
    }

    vTaskManagementSetState(pxContext, TASK_STATE_IDLE);
    pxContext->ulActivationTimeMs = 0U;
}

void vTaskManagementResetAllTasks(TaskContext_t *pxTaskContexts,
                                  uint32_t ulNumTasks)
{
    if ((pxTaskContexts == NULL) || (ulNumTasks == 0U)) {
        return;
    }

    prvLogManagementEvent("Frame reset - reinitialising task(s)", ulNumTasks);

    for (uint32_t i = 0U; i < ulNumTasks; i++) {
        vTaskManagementDestroyTask(&pxTaskContexts[i]);
    }
}

void vTaskManagementTerminateTask(TaskContext_t *pxContext)
{
    if ((pxContext == NULL) ||
        (xTaskManagementGetState(pxContext) != TASK_STATE_RUNNING)) {
        return;
    }

    if (pxContext->xTaskHandle == NULL) {
        vTaskManagementSetState(pxContext, TASK_STATE_COMPLETED);
        return;
    }

    /* Deadline miss handling uses FreeRTOS task deletion. */
    prvLogTaskEvent("[HRT]", pxContext->xConfig.pcTaskName,
                    "DEADLINE MISSED - TERMINATING",
                    ulTimeBaseGetCurrentMs(), pxContext->xConfig.ulEndMs);

    vTaskDelete(pxContext->xTaskHandle);
    pxContext->xTaskHandle = NULL;
    vTaskManagementSetState(pxContext, TASK_STATE_TERMINATED);
}
