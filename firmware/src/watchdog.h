// Free watchdog (FWDGT): resets the MCU if the main loop stalls (~1 s).
// The SWD updater holds it while the core is halted.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
void watchdog_init(void);
void watchdog_feed(void);
