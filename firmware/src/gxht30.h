// GXHT30 (SHT30-compatible) chamber temperature / humidity sensors.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stdint.h>
struct gxht30 {
    bool ok;
    int32_t temp_centi;  // 0.01 C
    int32_t rh_centi;    // 0.01 %RH
};
// Start a single-shot measurement (no clock stretching); read >= 16 ms later.
bool gxht30_start(uint8_t addr);
bool gxht30_read(uint8_t addr, struct gxht30 *out);
