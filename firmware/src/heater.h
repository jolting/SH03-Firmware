// Heater output stage with local safety interlocks. Built only with
// CONFIG_HEATERS=1.
//
// The drying controller (dryer.c) requests a duty per chamber; this module
// decides whether the heater may actually run. A heater runs only while:
//   - its chamber's fan is commanded to 100 % and (after spin-up) its tach
//     shows it turning (the tach is only valid at 100 %, see HARDWARE-MAP.md),
//   - its heater NTC reads valid and below HEATER_NTC_TRIP_DC (output is
//     throttled from HEATER_NTC_SOFT_DC upwards),
//   - its chamber air sensor reads valid and below HEATER_AIR_TRIP_CC.
// A violation latches a fault on that chamber (code as in the SH03 manual
// where one fits) until heater_clear().
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define HEATER_MAX_DUTY      70    // %
#define HEATER_NTC_SOFT_DC   850   // 0.1 C: throttle from here...
#define HEATER_NTC_TRIP_DC   1000  // ...to zero just before this trip point
#define HEATER_AIR_TRIP_CC   9000  // 0.01 C chamber air, absolute
#define HEATER_FAN_MIN_RATE  100   // tach edges/s at 100 % (measured ~170)
#define HEATER_FAN_GRACE_MS  10000 // spin-up before the tach is checked

void heater_init(void);
void heater_set(unsigned ch, unsigned duty);  // ch 0/1, duty %, clamped
void heater_service(void);      // every main loop pass: drives the pins
void heater_safety_task(void);  // every 100 ms

unsigned heater_duty(unsigned ch);   // effective duty right now (0 when off/tripped)
const char *heater_fault(unsigned ch);  // NULL, or a short code + reason
void heater_clear(unsigned ch);
int32_t thermistor_dc(unsigned ch);  // heater NTC, 0.1 C, INT32_MIN if invalid
