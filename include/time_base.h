/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#ifndef TIME_BASE_H
#define TIME_BASE_H

#include <stdint.h>

void vTimeBaseInit(uint32_t ulTickMs);
uint32_t ulTimeBaseGetCurrentMs(void);
void vTimeBaseSetMajorFrameMs(uint32_t ulMajorFrameMs);

#endif
