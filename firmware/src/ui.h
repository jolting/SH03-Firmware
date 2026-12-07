// Panel UI: touch keys and the segment LCD. Built only with CONFIG_HEATERS=1.
//
//   1/2     short: select chamber 1 <-> 2      long: both chambers
//   up/down idle: choose the profile           editing: change the value
//   start   idle: start drying                 running: stop
//   gear    short: edit temperature -> time -> done (saved)
//           long: keep-dry on/off
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include "touch.h"
void ui_init(void);
void ui_key(const struct key_event *ev);
void ui_task(void);  // every 250 ms: redraw, beeps on run events, edit timeout
