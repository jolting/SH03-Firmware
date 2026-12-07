// Heater output stage and interlocks, see heater.h.
//
// Output: software time-proportioning over a 1 s window (10 ms steps). The
// pins are driven from heater_service() on every main loop pass; if the loop
// stops, the watchdog resets the MCU and the reset handler drives them low.
//
// Chamber 1 = PB7 + NTC TH1 + fan PC6/PA8 + GXHT30 0x44; chamber 2 = PB6 +
// TH2 + PC7/PA9 + 0x45 (measured 2026-12-07).
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "heater.h"
#include "adc.h"
#include "board.h"
#include "fans.h"
#include "hal.h"
#include "heater_guard.h"
#include "proto.h"
#include "sched.h"
#include "tach.h"

#if !CONFIG_HEATERS
#error "heater.c is only built with CONFIG_HEATERS=1"
#endif

static unsigned req[2];       // requested duty
static unsigned eff[2];       // effective duty after throttling
static uint32_t on_since[2];  // ms when the request went from 0 to >0
static const char *fault[2];

// Heater-side NTC: ADC counts at -20, -10, ... 190, 199 C, from
// tools/ntc_table.py (a generic 100 k / beta 4092 NTC with a 10 k pull-up).
// Not calibrated against a reference thermometer yet.
static const uint16_t ntc_adc[] = {
    4060, 4030, 3982, 3906, 3795, 3639, 3433, 3177, 2878, 2552, 2216, 1890,
    1589, 1321, 1090, 896, 736, 605, 499, 413, 343, 287, 245,
};
#define NTC_N (sizeof(ntc_adc) / sizeof(ntc_adc[0]))
#define NTC_OPEN  4060u  // above: open circuit
#define NTC_SHORT 200u   // below: short circuit

static int32_t ntc_dc(uint32_t a)
{
    if (a > NTC_OPEN || a < NTC_SHORT)
        return INT32_MIN;
    if (a >= ntc_adc[0])
        return -200;
    for (unsigned i = 1; i < NTC_N; i++) {
        if (a >= ntc_adc[i]) {
            int32_t t0 = (int32_t) (i - 1) * 100 - 200;
            int32_t t1 = (i == NTC_N - 1) ? 1990 : (int32_t) i * 100 - 200;
            int32_t span = (int32_t) ntc_adc[i - 1] - ntc_adc[i];
            return t0 + (t1 - t0) * ((int32_t) ntc_adc[i - 1] - (int32_t) a) / span;
        }
    }
    return INT32_MIN;
}

static uint32_t ntc_raw(unsigned ch) { return adc_read(TH_ADC, ch ? TH_B_CH : TH_A_CH); }
int32_t thermistor_dc(unsigned ch) { return ntc_dc(ntc_raw(ch)); }

static void trip(unsigned ch, const char *why)
{
    if (!fault[ch])
        fault[ch] = why;
    eff[ch] = 0;
}

void heater_init(void)
{
    heaters_force_off();
    req[0] = req[1] = eff[0] = eff[1] = 0;
    fault[0] = fault[1] = 0;
}

void heater_set(unsigned ch, unsigned duty)
{
    if (ch > 1)
        return;
    if (duty > HEATER_MAX_DUTY)
        duty = HEATER_MAX_DUTY;
    if (duty && !req[ch])
        on_since[ch] = millis();
    req[ch] = duty;
    if (!duty)
        eff[ch] = 0;
}

unsigned heater_duty(unsigned ch) { return ch < 2 ? eff[ch] : 0; }
const char *heater_fault(unsigned ch) { return ch < 2 ? fault[ch] : 0; }

void heater_clear(unsigned ch)
{
    if (ch < 2) {
        fault[ch] = 0;
        req[ch] = eff[ch] = 0;
    }
}

void heater_service(void)
{
    unsigned phase = (millis() % 1000u) / 10u;  // 0..99
    for (unsigned ch = 0; ch < 2; ch++) {
        bool on = !fault[ch] && eff[ch] && phase < eff[ch];
        unsigned pin = ch ? HEATER_CH2_PIN : HEATER_CH1_PIN;
        if (on) gpio_high(HEATER_PORT, pin); else gpio_low(HEATER_PORT, pin);
    }
}

void heater_safety_task(void)
{
    uint32_t now = millis();
    for (unsigned ch = 0; ch < 2; ch++) {
        // Always watched, heating or not: a heater NTC this hot with the
        // output off means the heater is on by itself (manual's H2).
        uint32_t raw = ntc_raw(ch);
        int32_t dc = ntc_dc(raw);
        if (dc != INT32_MIN && dc >= HEATER_NTC_TRIP_DC + 100) {
            trip(ch, "H2 heater overheating");
            continue;
        }
        if (!req[ch] || fault[ch]) {
            eff[ch] = 0;
            continue;
        }
        if (raw < NTC_SHORT) { trip(ch, "N1 heater NTC short"); continue; }
        if (raw > NTC_OPEN) { trip(ch, "N2 heater NTC open"); continue; }
        if (dc >= HEATER_NTC_TRIP_DC) { trip(ch, "H2 heater NTC over limit"); continue; }
        int32_t air;
        if (!proto_chamber_temp(ch, &air)) { trip(ch, "S1 air sensor lost"); continue; }
        if (air >= HEATER_AIR_TRIP_CC) { trip(ch, "H2 chamber over 90 C"); continue; }
        if (fan_get(ch) < 100) { trip(ch, "F2 fan not at 100 %"); continue; }
        if (now - on_since[ch] > HEATER_FAN_GRACE_MS && tach_rate(ch) < HEATER_FAN_MIN_RATE) {
            trip(ch, "F2 fan not turning");
            continue;
        }
        // Throttle linearly from the soft limit to zero at the trip point.
        unsigned d = req[ch];
        if (dc > HEATER_NTC_SOFT_DC)
            d = d * (unsigned) (HEATER_NTC_TRIP_DC - dc) / (HEATER_NTC_TRIP_DC - HEATER_NTC_SOFT_DC);
        eff[ch] = d;
    }
}
