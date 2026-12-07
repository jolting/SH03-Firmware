// Moisture vents: latching actuators, two per chamber (bottom + back), each
// with an analog hall position sensor. A 65 ms high pulse on the "open" or
// "close" line moves one vent (docs/VENTS.md). Never both lines of
// a vent at once, one vent at a time, and at least 500 ms between pulses.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "vent.h"
#include "adc.h"
#include "board.h"
#include "hal.h"
#include "sched.h"

#define PULSE_MS     65u
#define GAP_MS       500u
#define SETTLE_MS    1000u   // after a pulse, before trusting the hall again
#define MAX_TRIES    3u
#define HALL_OPEN    2100u   // measured: closed ~1500-1770, open ~2500-2670

struct line {
    uint32_t port;
    uint8_t pin;
};
// [chamber][vent]: {close line, open line}, measured (docs/VENTS.md).
static const struct line lines[2][2][2] = {
    {{{GPIOB_BASE, 8}, {GPIOB_BASE, 9}}, {{GPIOA_BASE, 11}, {GPIOA_BASE, 12}}},
    {{{GPIOB_BASE, 13}, {GPIOB_BASE, 14}}, {{GPIOB_BASE, 15}, {GPIOC_BASE, 9}}},
};
// Hall sensor ADC2 channel per [chamber][vent] (measured).
static const uint8_t hall_ch[2][2] = {{13, 12}, {10, 11}};

static const struct line *active;  // line currently high, or NULL
static uint32_t pulse_end, next_ok, settle_until;

static bool want_set[2], want_open[2];
static uint8_t tries[2][2];
static bool fault[2];

static void all_low(void)
{
    for (unsigned c = 0; c < 2; c++)
        for (unsigned v = 0; v < 2; v++)
            for (unsigned l = 0; l < 2; l++)
                gpio_low(lines[c][v][l].port, lines[c][v][l].pin);
}

static bool start_pulse(unsigned chamber, unsigned vent, bool open)
{
    uint32_t now = millis();
    if (active || (int32_t) (now - next_ok) < 0)
        return false;
    all_low();
    active = &lines[chamber][vent][open ? 1 : 0];
    pulse_end = now + PULSE_MS;
    settle_until = now + SETTLE_MS;
    gpio_high(active->port, active->pin);
    return true;
}

bool vent_pulse(unsigned chamber, unsigned vent, bool open, const char **why)
{
    if (chamber > 1 || vent > 1) {
        *why = "usage: vent <1|2> <1|2> <open|close>";
        return false;
    }
    if (!start_pulse(chamber, vent, open)) {
        *why = "busy";
        return false;
    }
    return true;
}

uint16_t vent_hall(unsigned c, unsigned v) { return (c < 2 && v < 2) ? adc_read(HALL_ADC, hall_ch[c][v]) : 0; }
bool vent_is_open(unsigned c, unsigned v) { return vent_hall(c, v) > HALL_OPEN; }

void vent_request(unsigned c, bool open)
{
    if (c > 1)
        return;
    if (!want_set[c] || want_open[c] != open) {
        tries[c][0] = tries[c][1] = 0;
        fault[c] = false;
    }
    want_set[c] = true;
    want_open[c] = open;
}

bool vent_settled(unsigned c)
{
    return c < 2 && want_set[c] && vent_is_open(c, 0) == want_open[c] && vent_is_open(c, 1) == want_open[c];
}

bool vent_fault(unsigned c) { return c < 2 && fault[c]; }

void vent_service(void)
{
    if (active && (int32_t) (millis() - pulse_end) >= 0) {
        gpio_low(active->port, active->pin);
        active = 0;
        next_ok = millis() + GAP_MS;
    }
    if (!active)
        all_low();  // re-assert: no line high outside a pulse
}

void vent_task(void)
{
    if (active || (int32_t) (millis() - settle_until) < 0)
        return;
    for (unsigned c = 0; c < 2; c++) {
        if (!want_set[c])
            continue;
        for (unsigned v = 0; v < 2; v++) {
            if (vent_is_open(c, v) == want_open[c])
                continue;
            if (tries[c][v] >= MAX_TRIES) {
                fault[c] = true;
                continue;
            }
            if (start_pulse(c, v, want_open[c]))
                tries[c][v]++;
            return;  // one vent at a time
        }
    }
}
