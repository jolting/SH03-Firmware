// Vector table and reset handler.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include <stdint.h>
#include "gd32f30x.h"
#include "heater_guard.h"

extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
int main(void);

void Reset_Handler(void)
{
    // First thing after reset: heater pins driven low (they float as inputs
    // until now). No RAM is needed for this.
    heaters_force_off();

    uint32_t *src = &_sidata, *dst = &_sdata;
    while (dst < &_edata)
        *dst++ = *src++;
    for (dst = &_sbss; dst < &_ebss;)
        *dst++ = 0;
    SCB_CPACR |= 0xFu << 20;  // enable the FPU (CP10/CP11)
    __asm volatile("dsb; isb");
    main();
    for (;;)
        ;
}

static void Fault_Handler(void)
{
    heaters_force_off();
    for (;;)
        ;  // the watchdog resets us
}

static void Default_Handler(void)
{
    heaters_force_off();
    for (;;)
        ;
}

void SysTick_Handler(void);
void EXTI3_IRQHandler(void);
void UART3_IRQHandler(void);
void EXTI5_9_IRQHandler(void);

#define D Default_Handler
// Every IRQ defaults to Default_Handler (heaters off, wait for the watchdog);
// the used ones are then overridden.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"
__attribute__((section(".isr_vector"), used))
static void (*const vectors[16 + 68])(void) = {
    [0] = (void (*)(void)) & _estack,
    [1] = Reset_Handler,
    [2] = Fault_Handler,  // NMI
    [3] = Fault_Handler,  // HardFault
    [4] = Fault_Handler,  // MemManage
    [5] = Fault_Handler,  // BusFault
    [6] = Fault_Handler,  // UsageFault
    [11] = D, [12] = D, [14] = D,
    [15] = SysTick_Handler,
    [16 + 0 ... 16 + 67] = D,
    [16 + IRQ_EXTI3] = EXTI3_IRQHandler,
    [16 + IRQ_UART3] = UART3_IRQHandler,
    [16 + IRQ_EXTI5_9] = EXTI5_9_IRQHandler,
};
#pragma GCC diagnostic pop
