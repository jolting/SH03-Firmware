// Line protocol on J3 (UART3, 115200 8N1): newline-terminated ASCII lines,
// status from the dryer (hello, tel, chs, prof, key) and commands from the
// C6 (dry, keepdry, stop, prof, room, fan, vent, lcd, ...). Full list in
// firmware/README.md.
//
// Bytes >= 0x80 are ignored (line noise, e.g. while the C6 boots).
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stdint.h>
void proto_init(void);
void proto_poll(void);       // read and execute commands
void proto_telemetry(void);  // sensors + one "tel" line
void proto_touch(void);      // forward panel keys
bool proto_chamber_temp(unsigned ch, int32_t *centi);  // last GXHT30 reading, 0.01 C
bool proto_chamber_rh(unsigned ch, int32_t *centi);
bool proto_lcd_auto(void);  // false after "lcd auto 0" (manual LCD tests)    // last GXHT30 reading, 0.01 %RH
