// Absolute humidity from temperature and relative humidity.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdint.h>
// t in 0.01 C, rh in 0.01 %RH -> water vapour density in mg/m^3.
int32_t abs_humidity_mg(int32_t t_centi, int32_t rh_centi);
