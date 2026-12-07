// XW05A touch keys: INT on PA3 (EXTI3, falling edges: repeated pulses while a
// key is touched), code over I2C @0x41 (plain 1-byte read).
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stdint.h>
enum key { KEY_NONE = 0, KEY_CHAMBER = 1, KEY_SETTINGS, KEY_UP, KEY_DOWN, KEY_START };

#define TOUCH_LONG_MS 1500

struct key_event {
    enum key key;
    bool is_long;   // held >= TOUCH_LONG_MS (sent while still held)
    uint8_t raw;    // code byte read at the press
};

void touch_init(void);
// Call every ~20 ms. Returns true with an event: short presses on release,
// long presses once the hold time is reached.
bool touch_poll(struct key_event *ev);
struct touch_stats {
    uint32_t pulses, duration_ms, max_gap_ms;  // of the last finished press
};
const struct touch_stats *touch_last_stats(void);
// Diagnostics: interrupt edges seen and I2C reads that failed.
uint32_t touch_edges(void);
uint32_t touch_fails(void);
