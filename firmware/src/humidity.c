// Absolute humidity: vapour density = 2.16679 g K / J * p_v / T, with p_v =
// RH * e_s(T) and e_s from the Magnus formula (WMO coefficients over water),
// tabulated every 5 C from 0 to 100 C (no libm here) and interpolated.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "humidity.h"

// e_s in Pa at 0, 5, ... 100 C: 611.2 * exp(17.62 T / (243.12 + T)).
static const uint32_t es_pa[21] = {
    611, 872, 1226, 1702, 2333, 3160, 4234, 5613, 7367, 9580, 12345,
    15774, 19993, 25147, 31398, 38930, 47949, 58683, 71387, 86339, 103845,
};

int32_t abs_humidity_mg(int32_t t, int32_t rh)
{
    if (t < 0) t = 0;
    if (t > 10000) t = 10000;
    if (rh < 0) rh = 0;
    if (rh > 10000) rh = 10000;
    uint32_t i = (uint32_t) t / 500u, f = (uint32_t) t % 500u;
    uint32_t es = i >= 20 ? es_pa[20] : es_pa[i] + (es_pa[i + 1] - es_pa[i]) * f / 500u;
    uint64_t pv = (uint64_t) es * (uint32_t) rh / 10000u;  // Pa
    // mg/m^3 = 2166.79 * Pa / K; T in 0.01 K -> 216679 * Pa / (T * 100 / 100)
    return (int32_t) (pv * 216679u / (uint32_t) (t + 27315));
}
