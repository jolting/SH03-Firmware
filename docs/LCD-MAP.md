# SH03 segment LCD map

First located by analysing a backup of the original firmware, then
confirmed on the panel on 2026-12-07: our firmware lit each
digit and icon on its own while a camera watched. `firmware/src/lcd.c`
implements this map.

Every visible element is an LCD segment. That includes the chamber frames,
the row icons and the key symbols. Nothing is printed and lit on its own.
The backlight is switched by PB1 (high = on).

## Drivers and bus

There are two TM1621 drivers. Each has 32 RAM addresses of 4 bits, in 1/3 bias
and 4-COM mode. All lines are open-drain with board pull-ups, idle high.

| Chip | Chamber | CS | WR | RD | DATA |
|---|---|---|---|---|---|
| 0 | 1 | PB0 | PC4 | PC5 | PA7 |
| 1 | 2 | PB5 | PB3 | PB4 | PD2 |

- **PB3/PB4:** these are JTAG pins after reset. Set `SWJ_CFG = 010` (JTAG off,
  SWD kept) before using them.
- **Init commands** (each in its own CS frame): BIAS 1/3 4COM, RC256K, SYS DIS,
  WDT DIS, SYS EN, LCD ON, TONE OFF. The buzzer is not the TM1621 tone output.
- **Frame format:** MSB first; data is latched on the rising edge of WR.
  - Command: `100` + 8 command bits + 1 don't-care bit.
  - Write: `101` + 6-bit address + 4 bits per address. Successive addresses
    auto-increment.
  - Bit 3 of each nibble is sent first. All nibble values below use that
    convention.
- **Reads:** the chip can read its RAM back over RD (`110`). We keep a RAM
  shadow instead.

## Digits

A digit cell at address `a` covers `a` (high nibble) and `a+1` (low nibble).
That gives a glyph byte `g`: the high nibble goes to `a`, the low nibble to
`a+1`. Bits 0–6 are segments a–g, and the two chips are wired differently:

| glyph bit | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|---|
| chip 0 | d | c | b | a | e | g | f | spare |
| chip 1 | a | f | e | d | b | g | c | spare |

Bit 7 (bit 3 of address `a`) is not part of the digit. It is an icon, or
(chip 0) a segment of another digit. Rewriting a digit must preserve it.

**Quirk (chip 0, address 26: chamber 1, last minutes digit):**
- Its segments a, b, c and d are *also* driven through bit 3 of addresses 22,
  20, 14 and 12 (glyph bits 3, 2, 1, 0 respectively).
- Our firmware writes both places.
- On chamber 1, those four spare bits are therefore not icons.

## Per-chamber cells

Cells are numbered 0–19 per chamber. An icon is bit 3 of its address.

| cell | what | ch 1 (chip 0) addr | ch 2 (chip 1) addr |
|---|---|---|---|
| 0 | icon **AUTO** | 0 | 3 |
| 1–2 | humidity %, 2 digits | 0, 2 | 3, 1 |
| 3 | icon **% HU** | 2 | 1 |
| 4–7 | 4-character text: material name (PLA, PETG, ...) | 4, 6, 8, 10 | 11, 9, 7, 5 |
| 8–9 | set temperature, 2 digits | 12, 14 | 19, 17 |
| 10 | icon **°C TT** (target) | 16 | 17 |
| 11–12 | chamber air temperature, 2 digits | 16, 18 | 15, 13 |
| 13 | icon **°C CT** (current) | 18 | 13 |
| 14–17 | time remaining HH MM | 20, 22, 24, 26 | 27, 25, 23, 21 |
| 18 | icon **time colon** | 24 | 25 |
| 19 | icon **heating + fan symbol** | 10 | 23 |

## Shared icons

| What | Where |
|---|---|
| the five **key symbols** ½, gear, up, down, play/pause (bar index 0-4) | chip 1 addr 5, 7, 15, 19, 21 (bit 3) |
| **chamber 1 frame and ① badge, plus the middle row icons** (drop, spool, thermometer, hourglass) | chip 0 addr 26 bit 3 |
| **chamber 2 frame and ② badge** | chip 1 addr 27 bit 3 |

## Glyphs

**Digits:** standard 7-segment 0–9; `-` is segment g alone.

**Letters** (as drawn by `lcd.c`):

| letter | segments | note |
|---|---|---|
| A | abcefg | |
| B | all seven | drawn as 8 |
| C | adef | |
| E | adefg | |
| F | aefg | |
| G | acdef | |
| H | bcefg | |
| L | def | |
| N | abcef | ∩ |
| P | abefg | |
| S | acdfg | |
| T | aef | |
| U | bcdef | |
| V | bef | |
