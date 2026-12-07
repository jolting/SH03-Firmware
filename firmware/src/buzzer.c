// Buzzer (PB12, active high), driven from the main loop.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "buzzer.h"
#include "board.h"
#include "hal.h"
#include "sched.h"

static unsigned on_ms, left;  // left = remaining on/off phases
static uint32_t next;

void beep(unsigned ms, unsigned count)
{
    if (!count || !ms)
        return;
    on_ms = ms > 1000 ? 1000 : ms;
    left = count * 2 - 1;
    gpio_high(GPIOB_BASE, BUZZER_PIN);
    next = millis() + on_ms;
}

void buzzer_service(void)
{
    if (!left) {
        gpio_low(GPIOB_BASE, BUZZER_PIN);
        return;
    }
    if ((int32_t) (millis() - next) < 0)
        return;
    left--;
    if (left && (left & 1u) == 0)
        gpio_high(GPIOB_BASE, BUZZER_PIN);  // next beep
    else
        gpio_low(GPIOB_BASE, BUZZER_PIN);
    next = millis() + on_ms;
}
