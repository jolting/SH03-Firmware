// TM1621 segment LCD driver and SH03 panel layout.
//
// Bus: CS/WR/RD/DATA per chip, open drain with board pull-ups.
// Frames are MSB first and data is latched on the rising edge of WR:
//   command: 1 0 0 c7..c0 X
//   write:   1 0 1 a5..a0, then 4 bits per address (successive addressing)
// Nibble bit 3 goes out first, so RAM nibbles here match docs/LCD-MAP.md.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "lcd.h"
#include "board.h"
#include "hal.h"

struct tm_pin {
    uint32_t port;
    uint8_t pin;
};
struct tm_bus {
    struct tm_pin cs, wr, rd, data;
};
static const struct tm_bus bus[LCD_CHIPS] = {
    {{LCD0_CS}, {LCD0_WR}, {LCD0_RD}, {LCD0_DATA}},
    {{LCD1_CS}, {LCD1_WR}, {LCD1_RD}, {LCD1_DATA}},
};

static uint8_t ram[LCD_CHIPS][LCD_ADDRS];
static uint8_t sent[LCD_CHIPS][LCD_ADDRS];
static bool dirty[LCD_CHIPS];

// --- bus ---------------------------------------------------------------

static inline void pin_set(const struct tm_pin *p, bool v)
{
    if (v) gpio_high(p->port, p->pin); else gpio_low(p->port, p->pin);
}

// Open drain + pull-up: give each edge time to rise.
static inline void tm_delay(void)
{
    for (volatile int i = 0; i < 24; i++)
        ;
}

static void tm_bits(const struct tm_bus *b, uint32_t v, unsigned n)
{
    while (n--) {
        pin_set(&b->wr, false);
        pin_set(&b->data, (v >> n) & 1u);
        tm_delay();
        pin_set(&b->wr, true);
        tm_delay();
    }
}

static void tm_begin(const struct tm_bus *b)
{
    pin_set(&b->cs, false);
    tm_delay();
}

static void tm_end(const struct tm_bus *b)
{
    pin_set(&b->cs, true);
    pin_set(&b->data, true);
    tm_delay();
}

static void tm_cmd(const struct tm_bus *b, uint8_t c)
{
    tm_begin(b);
    tm_bits(b, 0x4u, 3);              // 100
    tm_bits(b, (uint32_t) c << 1, 9); // c7..c0, X = 0
    tm_end(b);
}

enum {
    TM_SYS_DIS = 0x00, TM_SYS_EN = 0x01, TM_LCD_ON = 0x03,
    TM_WDT_DIS = 0x05, TM_TONE_OFF = 0x08, TM_RC256K = 0x18,
    TM_BIAS13_4COM = 0x29,
};

// --- RAM shadow ------------------------------------------------------------

static void put(unsigned chip, unsigned addr, uint8_t nib)
{
    if (chip >= LCD_CHIPS || addr >= LCD_ADDRS)
        return;
    nib &= 0xFu;
    if (ram[chip][addr] != nib) {
        ram[chip][addr] = nib;
        dirty[chip] = true;
    }
}

void lcd_raw(unsigned chip, unsigned addr, uint8_t nibble) { put(chip, addr, nibble); }

void lcd_seg(unsigned chip, unsigned addr, unsigned bit, bool on)
{
    if (chip >= LCD_CHIPS || addr >= LCD_ADDRS || bit > 3)
        return;
    uint8_t m = (uint8_t) (1u << bit), v = ram[chip][addr];
    put(chip, addr, on ? (v | m) : (v & ~m));
}

void lcd_fill(bool on)
{
    for (unsigned c = 0; c < LCD_CHIPS; c++)
        for (unsigned a = 0; a < LCD_ADDRS; a++)
            put(c, a, on ? 0xF : 0);
}

void lcd_flush(void)
{
    for (unsigned c = 0; c < LCD_CHIPS; c++) {
        if (!dirty[c])
            continue;
        // One successive-address write from the first to the last change.
        int lo = -1, hi = -1;
        for (int a = 0; a < LCD_ADDRS; a++) {
            if (ram[c][a] != sent[c][a]) {
                if (lo < 0) lo = a;
                hi = a;
            }
        }
        dirty[c] = false;
        if (lo < 0)
            continue;
        const struct tm_bus *b = &bus[c];
        tm_begin(b);
        tm_bits(b, 0x5u, 3);  // 101
        tm_bits(b, (uint32_t) lo, 6);
        for (int a = lo; a <= hi; a++) {
            tm_bits(b, ram[c][a], 4);
            sent[c][a] = ram[c][a];
        }
        tm_end(b);
    }
}

// --- panel layout ----------------------------------------------------------
//
// A digit cell spans RAM addresses a (high nibble) and a+1 (low nibble) of
// its chamber's chip. Bit 7 of the glyph byte (= bit 3 at address a) is not
// part of the digit: it is an icon or, for chamber 1, a segment of the last
// minutes digit (see the quirk in put_glyph).

enum { DIGIT, ICON };
struct cell {
    uint8_t addr;
    uint8_t kind;
};

// [chamber][cell]; chamber 1 on chip 0, chamber 2 on chip 1.
static const struct cell layout[2][LCD_CELLS] = {
    {
        {0, ICON}, {0, DIGIT}, {2, DIGIT}, {2, ICON},
        {4, DIGIT}, {6, DIGIT}, {8, DIGIT}, {10, DIGIT},
        {12, DIGIT}, {14, DIGIT}, {16, ICON},
        {16, DIGIT}, {18, DIGIT}, {18, ICON},
        {20, DIGIT}, {22, DIGIT}, {24, DIGIT}, {26, DIGIT},
        {24, ICON}, {10, ICON},
    },
    {
        {3, ICON}, {3, DIGIT}, {1, DIGIT}, {1, ICON},
        {11, DIGIT}, {9, DIGIT}, {7, DIGIT}, {5, DIGIT},
        {19, DIGIT}, {17, DIGIT}, {17, ICON},
        {15, DIGIT}, {13, DIGIT}, {13, ICON},
        {27, DIGIT}, {25, DIGIT}, {23, DIGIT}, {21, DIGIT},
        {25, ICON}, {23, ICON},
    },
};
static const uint8_t shared_bar_addr[LCD_SHARED_BAR] = {5, 7, 15, 19, 21};  // chip 1

// Glyph byte bit for segments a..g; the two chips are wired differently.
enum { SA, SB, SC, SD, SE, SF, SG };
static const uint8_t seg_bit[2][7] = {
    {3, 2, 1, 0, 4, 6, 5},  // chip 0
    {0, 4, 6, 3, 2, 1, 5},  // chip 1
};

#define S(x) (1u << S##x)
static uint8_t glyph_segs(char c)
{
    switch (c) {
    case '0': case 'O': return S(A) | S(B) | S(C) | S(D) | S(E) | S(F);
    case '1': return S(B) | S(C);
    case '2': return S(A) | S(B) | S(D) | S(E) | S(G);
    case '3': return S(A) | S(B) | S(C) | S(D) | S(G);
    case '4': return S(B) | S(C) | S(F) | S(G);
    case '5': case 'S': return S(A) | S(C) | S(D) | S(F) | S(G);
    case '6': return S(A) | S(C) | S(D) | S(E) | S(F) | S(G);
    case '7': return S(A) | S(B) | S(C);
    case '8': case 'B': return 0x7F;
    case '9': return S(A) | S(B) | S(C) | S(D) | S(F) | S(G);
    case '-': return S(G);
    case 'A': return S(A) | S(B) | S(C) | S(E) | S(F) | S(G);
    case 'C': return S(A) | S(D) | S(E) | S(F);
    case 'E': return S(A) | S(D) | S(E) | S(F) | S(G);
    case 'F': return S(A) | S(E) | S(F) | S(G);
    case 'G': return S(A) | S(C) | S(D) | S(E) | S(F);
    case 'H': return S(B) | S(C) | S(E) | S(F) | S(G);
    case 'L': return S(D) | S(E) | S(F);
    case 'N': return S(A) | S(B) | S(C) | S(E) | S(F);
    case 'P': return S(A) | S(B) | S(E) | S(F) | S(G);
    case 'T': return S(A) | S(E) | S(F);
    case 'U': return S(B) | S(C) | S(D) | S(E) | S(F);
    case 'V': return S(B) | S(E) | S(F);
    case 'b': return S(C) | S(D) | S(E) | S(F) | S(G);
    case 'n': return S(C) | S(E) | S(G);
    case 'o': return S(C) | S(D) | S(E) | S(G);
    case 'r': return S(E) | S(G);
    case 't': return S(D) | S(E) | S(F) | S(G);
    case ' ': return 0;
    default: return 0x80;  // unknown
    }
}
#undef S

static void put_glyph(unsigned chip, unsigned addr, uint8_t segs)
{
    uint8_t g = 0;
    for (unsigned s = 0; s < 7; s++)
        if (segs & (1u << s))
            g |= (uint8_t) (1u << seg_bit[chip][s]);
    put(chip, addr, (ram[chip][addr] & 0x8u) | ((g >> 4) & 0x7u));
    put(chip, addr + 1, g & 0xFu);
    if (chip == 0 && addr == 26) {
        // Panel quirk: this digit's a/b/c/d segments are on bit 3 of
        // addresses 22/20/14/12 (the spare bit of those digits).
        static const uint8_t alt[4] = {12, 14, 20, 22};  // glyph bits 0-3
        for (unsigned i = 0; i < 4; i++)
            put(0, alt[i], (ram[0][alt[i]] & 0x7u) | (((g >> i) & 1u) << 3));
    }
}

bool lcd_char(unsigned ch, enum lcd_cell cell, char c)
{
    if (ch > 1 || cell >= LCD_CELLS || layout[ch][cell].kind != DIGIT)
        return false;
    uint8_t s = glyph_segs(c);
    if (s & 0x80)
        return false;
    put_glyph(ch, layout[ch][cell].addr, s);
    return true;
}

void lcd_icon(unsigned ch, enum lcd_cell cell, bool on)
{
    if (ch > 1 || cell >= LCD_CELLS || layout[ch][cell].kind != ICON)
        return;
    lcd_seg(ch, layout[ch][cell].addr, 3, on);
}

void lcd_num2(unsigned ch, enum lcd_cell tens, int v)
{
    if (v < 0 || v > 99) {
        lcd_char(ch, tens, '-');
        lcd_char(ch, tens + 1, '-');
        return;
    }
    lcd_char(ch, tens, v >= 10 ? (char) ('0' + v / 10) : LCD_BLANK);
    lcd_char(ch, tens + 1, (char) ('0' + v % 10));
}

void lcd_text(unsigned ch, const char *s)
{
    unsigned n = 0;
    while (n < 4 && s[n])
        n++;
    for (unsigned i = 0; i < 4; i++) {
        char c = i < 4 - n ? LCD_BLANK : s[i - (4 - n)];
        if (!lcd_char(ch, LCD_TEXT0 + i, c))
            lcd_char(ch, LCD_TEXT0 + i, '-');
    }
}

void lcd_time(unsigned ch, int minutes)
{
    if (minutes < 0 || minutes > 99 * 60 + 59) {
        for (unsigned i = 0; i < 4; i++)
            lcd_char(ch, LCD_HH_TENS + i, '-');
        return;
    }
    int h = minutes / 60, m = minutes % 60;
    lcd_char(ch, LCD_HH_TENS, (char) ('0' + h / 10));
    lcd_char(ch, LCD_HH_ONES, (char) ('0' + h % 10));
    lcd_char(ch, LCD_MM_TENS, (char) ('0' + m / 10));
    lcd_char(ch, LCD_MM_ONES, (char) ('0' + m % 10));
}

void lcd_shared_bar(unsigned idx, bool on)
{
    if (idx < LCD_SHARED_BAR)
        lcd_seg(1, shared_bar_addr[idx], 3, on);
}

void lcd_shared_pair(bool on)
{
    lcd_seg(0, 26, 3, on);
    lcd_seg(1, 27, 3, on);
}

// --- init --------------------------------------------------------------------

void lcd_init(void)
{
    RCU_APB2EN |= RCU_APB2_PA | RCU_APB2_PB | RCU_APB2_PC | RCU_APB2_PD | RCU_APB2_AFIO;
    // PB3/PB4 are JTDO/NJTRST after reset. SWJ_CFG = 010: JTAG off, SW-DP
    // kept (the C6 needs SWD). Never use 100, which disables SWD too.
    AFIO_PCF0 = (AFIO_PCF0 & ~(7u << 24)) | (2u << 24);

    for (unsigned c = 0; c < LCD_CHIPS; c++) {
        const struct tm_pin *p[4] = {&bus[c].cs, &bus[c].wr, &bus[c].rd, &bus[c].data};
        for (unsigned i = 0; i < 4; i++) {
            gpio_high(p[i]->port, p[i]->pin);
            gpio_mode(p[i]->port, p[i]->pin, GPIO_OUT_OD);
        }
    }
    tm_delay();
    static const uint8_t init_cmds[] = {
        TM_BIAS13_4COM, TM_RC256K, TM_SYS_DIS, TM_WDT_DIS, TM_SYS_EN, TM_LCD_ON, TM_TONE_OFF,
    };
    for (unsigned c = 0; c < LCD_CHIPS; c++)
        for (unsigned i = 0; i < sizeof(init_cmds); i++)
            tm_cmd(&bus[c], init_cmds[i]);

    // Clear: mark every address changed so the first flush writes all.
    for (unsigned c = 0; c < LCD_CHIPS; c++) {
        for (unsigned a = 0; a < LCD_ADDRS; a++) {
            ram[c][a] = 0;
            sent[c][a] = 0xFF;
        }
        dirty[c] = true;
    }
    lcd_flush();
}
