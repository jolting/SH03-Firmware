// Drying controller: per chamber heat-up -> drying (vents open) -> cool-down,
// and keep-dry mode. Built only with CONFIG_HEATERS=1.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum dryer_state {
    DRYER_IDLE,
    DRYER_HEATUP,    // heating, vents closed, until the air reaches target
    DRYER_DRYING,    // holding target, vents open, timer running
    DRYER_COOLDOWN,  // heater off, vents closed, fan on
    DRYER_KD_WAIT,   // keep-dry: everything off, watching humidity
    DRYER_FAULT,     // heater off, vents closed; cleared by stop
};

struct dryer_status {
    enum dryer_state state;
    bool keepdry;
    unsigned profile;      // index
    unsigned target_c;
    unsigned rh_target;
    uint32_t left_s;       // drying time left (0 when not counting)
    unsigned duty;         // effective heater duty %
    const char *fault;     // NULL or code + reason
    bool vent_open[2];     // from the hall sensors
    bool vent_fault;
    int32_t ah_mg;         // chamber absolute humidity, mg/m3 (-1 = none)
    int32_t ah_ref_mg;     // vent reference (-1 = none yet)
    bool ref_is_room;      // reference comes from a room reading
};

void dryer_init(void);
void dryer_task(void);  // once a second
bool dryer_start(unsigned ch, unsigned profile, bool keepdry, unsigned rh, const char **why);
void dryer_stop(unsigned ch);  // also clears a fault
void dryer_status(unsigned ch, struct dryer_status *st);
const char *dryer_state_name(enum dryer_state s);
// Optional room reading from the C6 (e.g. a Home Assistant sensor); used as
// the vent reference while it is less than 10 minutes old.
void dryer_set_room(int32_t t_centi, int32_t rh_centi);
