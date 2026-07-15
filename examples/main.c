/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#include "timeline_scheduler.h"
#include "uart.h"
#include "FreeRTOS.h"
#include "task.h"

static void prvBusyWaitMs(uint32_t ulDelayMs)
{
    /* HRT demo work does not voluntarily block. */
    TickType_t xStartTick = xTaskGetTickCount();
    TickType_t xDelayTicks = pdMS_TO_TICKS(ulDelayMs);

    while ((xTaskGetTickCount() - xStartTick) < xDelayTicks) {
        ;
    }
}

static void vHRTTask1(void *pvParameters)
{
    (void) pvParameters;
    prvBusyWaitMs(4);
}

static void vHRTTask2(void *pvParameters)
{
    (void) pvParameters;
    prvBusyWaitMs(5);
}

static void vSRTTask1(void *pvParameters)
{
    (void) pvParameters;
    vTaskDelay(pdMS_TO_TICKS(2));
}

static void vSRTTask2(void *pvParameters)
{
    (void) pvParameters;
    vTaskDelay(pdMS_TO_TICKS(2));
}

static TimelineTaskConfig_t xTaskConfigs[] = {
    { "HRTTask1", vHRTTask1, TASK_TYPE_HARD_RT, 21, 27, 2,
      configMINIMAL_STACK_SIZE, NULL },
    { "HRTTask2", vHRTTask2, TASK_TYPE_HARD_RT, 41, 44, 4,
      configMINIMAL_STACK_SIZE, NULL },
    { "SRTTask1", vSRTTask1, TASK_TYPE_SOFT_RT, 44, 50, 4,
      configMINIMAL_STACK_SIZE, NULL },
    { "SRTTask2", vSRTTask2, TASK_TYPE_SOFT_RT, 44, 50, 4,
      configMINIMAL_STACK_SIZE, NULL }
};

static TimelineSchedulerConfig_t xSchedulerConfig = {
    .ulMajorFrameMs = 100,
    .ulNumSubframes = 10,
    .pxTaskConfigs = xTaskConfigs,
    .ulNumTasks = sizeof(xTaskConfigs) / sizeof(TimelineTaskConfig_t)
};

#ifdef TIMELINE_RUN_REGRESSION_TESTS
static TimelineTaskConfig_t xOverlappingHRTConfigs[] = {
    { "OverlapA", vHRTTask1, TASK_TYPE_HARD_RT, 11, 18, 1,
      configMINIMAL_STACK_SIZE, NULL },
    { "OverlapB", vHRTTask1, TASK_TYPE_HARD_RT, 15, 19, 1,
      configMINIMAL_STACK_SIZE, NULL }
};

static TimelineTaskConfig_t xMinimalGapConfigs[] = {
    { "GapA", vHRTTask1, TASK_TYPE_HARD_RT, 11, 15, 1,
      configMINIMAL_STACK_SIZE, NULL },
    { "GapB", vHRTTask1, TASK_TYPE_HARD_RT, 15, 19, 1,
      configMINIMAL_STACK_SIZE, NULL }
};

static void prvRunConfigurationRegressionTests(void)
{
    /* These tests validate configs without starting the scheduler. */
    TimelineSchedulerConfig_t xOverlapConfig = {
        .ulMajorFrameMs = 100,
        .ulNumSubframes = 10,
        .pxTaskConfigs = xOverlappingHRTConfigs,
        .ulNumTasks = sizeof(xOverlappingHRTConfigs) / sizeof(TimelineTaskConfig_t)
    };
    TimelineSchedulerConfig_t xMinimalGapConfig = {
        .ulMajorFrameMs = 100,
        .ulNumSubframes = 10,
        .pxTaskConfigs = xMinimalGapConfigs,
        .ulNumTasks = sizeof(xMinimalGapConfigs) / sizeof(TimelineTaskConfig_t)
    };

    if (xTimelineSchedulerValidateConfig(&xOverlapConfig) == pdFAIL) {
        UART_printf("Test 1 - overlapping HRT rejected: PASSED\n");
    } else {
        UART_printf("Test 1 - overlapping HRT rejected: FAILED\n");
    }

    if (xTimelineSchedulerValidateConfig(&xMinimalGapConfig) == pdPASS) {
        UART_printf("Test 2 - minimal HRT gap accepted: PASSED\n");
    } else {
        UART_printf("Test 2 - minimal HRT gap accepted: FAILED\n");
    }
}

static void vRegressionMonitorTask(void *pvParameters)
{
    (void) pvParameters;

    /* Wait long enough to observe tasks, but before the 100ms major frame resets the stats to 0. */
    vTaskDelay(pdMS_TO_TICKS(95));

    TimelineSchedulerStats_t xStats = { 0 };
    if (xTimelineSchedulerGetStats(&xStats) != pdPASS) {
        UART_printf("Test 3 - stats API: FAILED\n");
    } else {
        UART_printf("Test 3 - stats API: PASSED\n");
    }

    UART_printf((xStats.ulHRTActivations >= 2U)
                ? "Test 4 - HRT activation timing: PASSED\n"
                : "Test 4 - HRT activation timing: FAILED\n");
    UART_printf((xStats.ulDeadlineMisses >= 1U)
                ? "Test 5 - HRT deadline miss termination: PASSED\n"
                : "Test 5 - HRT deadline miss termination: FAILED\n");
    UART_printf((xStats.ulSRTActivations >= 1U)
                ? "Test 6 - SRT idle-time execution: PASSED\n"
                : "Test 6 - SRT idle-time execution: FAILED\n");
    UART_printf((xStats.ulMaxReleaseJitterTicks <= 1U)
                ? "Test 7 - release jitter <= 1 tick: PASSED\n"
                : "Test 7 - release jitter <= 1 tick: FAILED\n");
    UART_printf((xStats.ulMaxOverheadPermille <= 100U)
                ? "Test 8 - overhead <= 10 percent: PASSED\n"
                : "Test 8 - overhead <= 10 percent: FAILED\n");
    UART_printf((xStats.ulIdleTicks > 0U)
                ? "Test 9 - idle time trace: PASSED\n"
                : "Test 9 - idle time trace: FAILED\n");

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
#endif

int main(void)
{
    UART_init();
    UART_printf("Timeline Scheduler Demo Starting...\n");

    if (xTimelineSchedulerInit(&xSchedulerConfig) != pdPASS) {
        UART_printf("Scheduler initialization failed!\n");
        return -1;
    }

#ifdef TIMELINE_RUN_REGRESSION_TESTS
    prvRunConfigurationRegressionTests();

    (void) xTaskCreate(vRegressionMonitorTask,
                       "Regression",
                       configMINIMAL_STACK_SIZE * 2U,
                       NULL,
                       tskIDLE_PRIORITY + 2U,
                       NULL);
#endif

    vTaskStartScheduler();

    for (;;) {
        ;
    }
}

void vApplicationIdleHook(void)
{
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void) xTask;
    UART_printf("Stack overflow in task: ");
    UART_printf(pcTaskName);
    UART_printf("\n");

    for (;;) {
        ;
    }
}

void vApplicationMallocFailedHook(void)
{
    UART_printf("Memory allocation failed!\n");

    for (;;) {
        ;
    }
}