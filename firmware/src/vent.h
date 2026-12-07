// Moisture vents (2 per chamber: vent 0 = bottom, vent 1 = back). See
// docs/WIRING.md.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// One manual 65 ms pulse (diagnostics). chamber 0/1, vent 0/1.
bool vent_pulse(unsigned chamber, unsigned vent, bool open, const char **why);

// Closed-loop: request both vents of a chamber open or closed. vent_task()
// pulses each vent whose hall sensor disagrees, up to 3 tries, one at a time.
void vent_request(unsigned chamber, bool open);
bool vent_is_open(unsigned chamber, unsigned vent);   // from the hall sensor
bool vent_settled(unsigned chamber);                  // both match the request
bool vent_fault(unsigned chamber);                    // a vent did not move
uint16_t vent_hall(unsigned chamber, unsigned vent);  // raw ADC

void vent_service(void);  // every main loop pass: ends pulses, keeps lines low
void vent_task(void);     // every 100 ms
