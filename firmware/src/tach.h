// Fan tachometers (PA8/PA9).
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdint.h>
void tach_init(void);
void tach_task(void);              // call once a second
uint32_t tach_rate(unsigned fan);  // tach edges per second, fan 0 or 1
