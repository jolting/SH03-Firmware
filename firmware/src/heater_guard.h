// Heater outputs. The only module allowed to touch the heater pins.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once

// Drive both heater pins low (off). Safe to call at any time, from anywhere.
void heaters_force_off(void);

