/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#include "uart.h"

void UART_init(void)
{
    UART0_BAUDDIV = 16U;
    UART0_CTRL = 1U;
}

void UART_printf(const char *s)
{
    while (*s != '\0') {
        UART0_DATA = (uint32_t)*s;
        s++;
    }
}

void UART_printf_ull(uint64_t ull)
{
    char buffer[20];
    uint32_t i = 0U;

    if (ull == 0U) {
        UART0_DATA = (uint32_t)'0';
        return;
    }

    while ((ull > 0U) && (i < sizeof(buffer))) {
        buffer[i] = (char)('0' + (ull % 10U));
        ull /= 10U;
        i++;
    }

    while (i > 0U) {
        i--;
        UART0_DATA = (uint32_t)buffer[i];
    }
}
