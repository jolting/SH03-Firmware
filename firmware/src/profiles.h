// Drying profiles: name, chamber temperature, time, keep-dry humidity.
// Stored in the last flash page; editable over the J3 protocol.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define PROFILE_COUNT      10
#define PROFILE_NAME_LEN   4     // fits the 4-character LCD field
#define PROFILE_MIN_TEMP   35
#define PROFILE_MAX_TEMP   80    // chamber air, C
#define PROFILE_MAX_MIN    (48u * 60u)
#define PROFILE_MIN_RH     5
#define PROFILE_MAX_RH     60

struct profile {
    char name[PROFILE_NAME_LEN + 1];
    uint8_t temp_c;      // chamber air target
    uint8_t rh;          // keep-dry target, %RH
    uint16_t minutes;    // drying time
};

void profiles_init(void);  // load from flash, defaults if absent/corrupt
const struct profile *profile_get(unsigned i);  // NULL if out of range
bool profile_set(unsigned i, const char *name, unsigned temp_c, unsigned minutes, unsigned rh, const char **why);
bool profiles_save(void);
void profiles_defaults(void);
