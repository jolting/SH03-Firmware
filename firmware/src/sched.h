// 1 ms tick and cooperative, run-to-completion task scheduler.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdint.h>

void sched_init(void);
uint32_t millis(void);
void delay_ms(uint32_t ms);  // busy wait; bring-up code only

struct task {
    const char *name;
    uint32_t period_ms;
    void (*fn)(void);
    uint32_t next;
};
// Run every due task once; call from the main loop.
void sched_run(struct task *tasks, unsigned n);
