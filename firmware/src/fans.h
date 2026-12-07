// Chamber fans: TIMER7 CH0/CH1 PWM, 1 kHz (PC6/PC7). Duty 0-100 %.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
void fans_init(void);
void fan_set(unsigned fan, unsigned percent);  // fan 0 or 1
unsigned fan_get(unsigned fan);  // effective duty (max of set and floor)
void fan_set_floor(unsigned percent);  // minimum duty on both fans (heater interlock)
