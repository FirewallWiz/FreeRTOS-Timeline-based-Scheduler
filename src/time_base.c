/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#include "time_base.h"
#include "FreeRTOS.h"
#include "task.h"

static uint32_t ulTickMs = 1U;
static uint32_t ulMajorFrameMs = 100U;
static TickType_t xBaseTicks = 0U;

void vTimeBaseInit(uint32_t ulTickMsParam)
{
    configASSERT(ulTickMsParam > 0U);
    ulTickMs = ulTickMsParam;
    xBaseTicks = xTaskGetTickCount();
}

uint32_t ulTimeBaseGetCurrentMs(void)
{
    TickType_t xCurrentTicks = xTaskGetTickCount();
    uint32_t ulTotalMs = (uint32_t) ((xCurrentTicks - xBaseTicks) * ulTickMs);

    return ulTotalMs % ulMajorFrameMs;
}

void vTimeBaseSetMajorFrameMs(uint32_t ulMajorFrameMsParam)
{
    configASSERT(ulMajorFrameMsParam > 0U);
    ulMajorFrameMs = ulMajorFrameMsParam;
}
