// Tick and scheduler.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "sched.h"
#include "clock.h"
#include "gd32f30x.h"

static volatile uint32_t ticks;

void SysTick_Handler(void) { ticks++; }

void sched_init(void)
{
    SYST_RVR = clock_sys_hz / 1000u - 1u;
    SYST_CVR = 0;
    SYST_CSR = 7;  // processor clock, interrupt, enable
}

uint32_t millis(void) { return ticks; }

void delay_ms(uint32_t ms)
{
    uint32_t t0 = ticks;
    while (ticks - t0 < ms)
        ;
}

void sched_run(struct task *tasks, unsigned n)
{
    uint32_t now = ticks;
    for (unsigned i = 0; i < n; i++) {
        if ((int32_t) (now - tasks[i].next) >= 0) {
            tasks[i].next = now + tasks[i].period_ms;
            tasks[i].fn();
        }
    }
}
