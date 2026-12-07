// Fan tachometers MC_K_FAN1_FG/FAN2_FG on PA8/PA9: falling edges counted on
// EXTI8/EXTI9 and turned into edges per second once a second.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "tach.h"
#include "board.h"
#include "hal.h"
#include "sched.h"

static volatile uint32_t edges[2];
static uint32_t last_edges[2], rate[2], last_ms;

void EXTI5_9_IRQHandler(void)
{
    uint32_t pd = EXTI_PD & (3u << 8);
    EXTI_PD = pd;
    if (pd & (1u << 8)) edges[0]++;
    if (pd & (1u << 9)) edges[1]++;
}

void tach_init(void)
{
    RCU_APB2EN |= RCU_APB2_PA | RCU_APB2_AFIO;
    for (unsigned pin = 8; pin <= 9; pin++) {
        gpio_high(GPIOA_BASE, pin);  // pull-up (open-collector FG)
        gpio_mode(GPIOA_BASE, pin, GPIO_IN_PULL);
    }
    AFIO_EXTISS2 &= ~0xFFu;  // EXTI8/9 <- PA8/PA9
    EXTI_FTEN |= 3u << 8;
    EXTI_INTEN |= 3u << 8;
    irq_enable(IRQ_EXTI5_9);
    last_ms = millis();
}

void tach_task(void)
{
    uint32_t now = millis(), dt = now - last_ms;
    if (dt == 0)
        return;
    for (unsigned i = 0; i < 2; i++) {
        uint32_t e = edges[i];
        rate[i] = (e - last_edges[i]) * 1000u / dt;
        last_edges[i] = e;
    }
    last_ms = now;
}

uint32_t tach_rate(unsigned fan) { return fan < 2 ? rate[fan] : 0; }
