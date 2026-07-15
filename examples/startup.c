/*
 * FreeRTOS Timeline Scheduler
 * SPDX-License-Identifier: MIT
 */

#include <stdint.h>

extern void vPortSVCHandler(void);
extern void xPortPendSVHandler(void);
extern void xPortSysTickHandler(void);

static void HardFault_Handler(void) __attribute__((naked));
static void Default_Handler(void) __attribute__((naked));
void Reset_Handler(void) __attribute__((naked));

extern int main(void);
extern uint32_t _estack;

const uint32_t *isr_vector[] __attribute__((section(".isr_vector"), used)) =
{
    (uint32_t *)&_estack,
    (uint32_t *)&Reset_Handler,
    (uint32_t *)&Default_Handler,
    (uint32_t *)&HardFault_Handler,
    (uint32_t *)&Default_Handler,
    (uint32_t *)&Default_Handler,
    (uint32_t *)&Default_Handler,
    0,
    0,
    0,
    0,
    (uint32_t *)&vPortSVCHandler,
    (uint32_t *)&Default_Handler,
    0,
    (uint32_t *)&xPortPendSVHandler,
    (uint32_t *)&xPortSysTickHandler,
};

void Reset_Handler(void)
{
    main();
}

void Default_Handler(void)
{
    __asm volatile
    (
        ".align 8             \n"
        "Infinite_Loop:       \n"
        " b Infinite_Loop     \n"
        ".ltorg               \n"
    );
}

void HardFault_Handler(void)
{
    __asm volatile
    (
        ".align 8             \n"
        "HardFault_Loop:      \n"
        " b HardFault_Loop    \n"
        ".ltorg               \n"
    );
}
