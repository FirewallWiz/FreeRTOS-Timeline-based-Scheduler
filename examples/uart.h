/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#ifndef UART_H
#define UART_H

#include <stdint.h>

#define UART0_ADDRESS   (0x40004000UL)
#define UART0_DATA      (*((volatile uint32_t *)(UART0_ADDRESS + 0UL)))
#define UART0_CTRL      (*((volatile uint32_t *)(UART0_ADDRESS + 8UL)))
#define UART0_BAUDDIV   (*((volatile uint32_t *)(UART0_ADDRESS + 16UL)))

void UART_init(void);
void UART_printf(const char *s);
void UART_printf_ull(uint64_t ull);

#endif
