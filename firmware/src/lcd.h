// Segment LCD: two TM1621 drivers (chip 0 = chamber 1, chip 1 = chamber 2),
// 32 x 4-bit RAM each. Layout in docs/LCD-MAP.md.
//
// Drawing functions only change a RAM shadow; lcd_flush() sends whatever
// changed to the chips.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define LCD_CHIPS  2
#define LCD_ADDRS  32

// Per-chamber layout cells, indices as in docs/LCD-MAP.md.
enum lcd_cell {
    LCD_ICON0 = 0,
    LCD_HUM_TENS = 1, LCD_HUM_ONES = 2, LCD_ICON3 = 3,
    LCD_TEXT0 = 4, LCD_TEXT1, LCD_TEXT2, LCD_TEXT3,
    LCD_SET_TENS = 8, LCD_SET_ONES = 9, LCD_ICON10 = 10,
    LCD_AIR_TENS = 11, LCD_AIR_ONES = 12, LCD_ICON13 = 13,
    LCD_HH_TENS = 14, LCD_HH_ONES, LCD_MM_TENS, LCD_MM_ONES,
    LCD_ICON18 = 18, LCD_ICON19 = 19,
    LCD_CELLS = 20,
};

#define LCD_BLANK  ' '

void lcd_init(void);
void lcd_flush(void);

// Low level: one 4-bit RAM nibble / one segment (bit 0-3) of a chip.
void lcd_raw(unsigned chip, unsigned addr, uint8_t nibble);
void lcd_seg(unsigned chip, unsigned addr, unsigned bit, bool on);
void lcd_fill(bool on);

// Chamber-level (ch = 0 or 1).
bool lcd_char(unsigned ch, enum lcd_cell cell, char c);  // '0'-'9', '-', ' ', letters in lcd.c
void lcd_icon(unsigned ch, enum lcd_cell cell, bool on);
void lcd_num2(unsigned ch, enum lcd_cell tens, int value);  // <0 or >99: "--"
void lcd_text(unsigned ch, const char *s);                  // 4 cells, right aligned
void lcd_time(unsigned ch, int minutes);                    // HH:MM cells, <0: "----"

// Icons outside the chamber cells: the five key symbols (bar 0-4: 1/2, gear,
// up, down, play/pause) and the frames (pair: chamber 1 frame + badge + the
// middle row icons, and chamber 2 frame + badge).
#define LCD_SHARED_BAR   5  // 5 icons, index 0-4
void lcd_shared_bar(unsigned idx, bool on);
void lcd_shared_pair(bool on);
