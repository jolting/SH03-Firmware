// Buzzer (PB12, active high): non-blocking beeps.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
void beep(unsigned on_ms, unsigned count);  // count beeps, equal gaps
void buzzer_service(void);                  // every main loop pass
