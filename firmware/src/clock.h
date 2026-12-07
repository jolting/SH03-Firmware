// System clock: 8 MHz crystal -> PLL x9 -> 72 MHz.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
// Returns false if the crystal did not start (then we run on IRC8M, 8 MHz).
bool clock_init(void);
extern unsigned clock_sys_hz, clock_apb1_hz, clock_apb2_hz;
