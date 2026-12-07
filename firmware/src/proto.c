// Line protocol on J3, telemetry and the J3 side of the panel keys (see proto.h).
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "proto.h"
#include "adc.h"
#include "board.h"
#include "fans.h"
#include "gxht30.h"
#include "lcd.h"
#include "tach.h"
#include "vent.h"
#if CONFIG_HEATERS
#include "dryer.h"
#include "heater.h"
#include "profiles.h"
#include "ui.h"
#endif
#include "sched.h"
#include "touch.h"
#include "uart.h"
#include "util.h"

#define FW_VERSION "0.1.0"
#if CONFIG_HEATERS
#define HEATERS "on"
#else
#define HEATERS "off"
#endif

static char line[64];
static unsigned line_len;
static struct gxht30 sens[2];
static bool lcd_auto = true;  // draw sensor readings; "lcd auto 0" for manual tests

bool proto_chamber_temp(unsigned ch, int32_t *centi)
{
    if (ch > 1 || !sens[ch].ok)
        return false;
    *centi = sens[ch].temp_centi;
    return true;
}

bool proto_chamber_rh(unsigned ch, int32_t *centi)
{
    if (ch > 1 || !sens[ch].ok)
        return false;
    *centi = sens[ch].rh_centi;
    return true;
}

static void send(struct strbuf *b)
{
    sb_str(b, "\n");
    uart_write(b->p, b->len);
}

void proto_init(void)
{
    uart_puts("hello sh03-fw " FW_VERSION " heaters=" HEATERS "\n");
    gxht30_start(GXHT30_ADDR_CH1);
    gxht30_start(GXHT30_ADDR_CH2);
}

// lcd auto <0|1> | all <0|1> | raw <chip> <addr> <0-15> | seg <chip> <addr> <bit> <0|1>
//     | char <ch> <cell> <c> | icon <ch> <cell> <0|1> | text <ch> <str> | time <ch> <min>
//     | bar <0-4> <0|1> | pair <0|1>          (ch = 1|2, cell = 0-19, see docs/LCD-MAP.md)
static void lcd_cmd(const char *s, struct strbuf *b)
{
    char w[8], a1[8], a2[8], a3[8], a4[8];
    s = str_word(s, w, sizeof(w));
    s = str_word(s, a1, sizeof(a1));
    s = str_word(s, a2, sizeof(a2));
    s = str_word(s, a3, sizeof(a3));
    str_word(s, a4, sizeof(a4));
    int32_t n1 = str_int(a1), n2 = str_int(a2), n3 = str_int(a3), n4 = str_int(a4);
    unsigned ch = (unsigned) n1 - 1u;
    bool ok = true;
    if (str_eq(w, "auto") && a1[0]) {
        lcd_auto = n1 != 0;
    } else if (str_eq(w, "all") && a1[0]) {
        lcd_fill(n1 != 0);
    } else if (str_eq(w, "raw") && a3[0]) {
        lcd_raw((unsigned) n1, (unsigned) n2, (uint8_t) n3);
    } else if (str_eq(w, "seg") && a4[0]) {
        lcd_seg((unsigned) n1, (unsigned) n2, (unsigned) n3, n4 != 0);
    } else if (str_eq(w, "char") && a3[0] && ch < 2) {
        ok = lcd_char(ch, (enum lcd_cell) n2, a3[0]);
    } else if (str_eq(w, "icon") && a3[0] && ch < 2) {
        lcd_icon(ch, (enum lcd_cell) n2, n3 != 0);
    } else if (str_eq(w, "text") && ch < 2) {
        lcd_text(ch, a2);
    } else if (str_eq(w, "time") && a2[0] && ch < 2) {
        lcd_time(ch, (int) n2);
    } else if (str_eq(w, "bar") && a2[0]) {
        lcd_shared_bar((unsigned) n1, n2 != 0);
    } else if (str_eq(w, "pair") && a1[0]) {
        lcd_shared_pair(n1 != 0);
    } else {
        ok = false;
    }
    lcd_flush();
    sb_str(b, ok ? "ok lcd" : "err lcd usage");
}

#if CONFIG_HEATERS
static void prof_line(unsigned i)
{
    const struct profile *p = profile_get(i);
    char out[48];
    struct strbuf b = {out, 0, sizeof(out)};
    out[0] = 0;
    sb_str(&b, "prof ");
    sb_int(&b, (int32_t) i);
    sb_str(&b, " ");
    sb_str(&b, p->name);
    sb_str(&b, " ");
    sb_int(&b, p->temp_c);
    sb_str(&b, " ");
    sb_int(&b, p->minutes);
    sb_str(&b, " ");
    sb_int(&b, p->rh);
    send(&b);
}

// prof list | prof set <0-9> <name> <C> <min> <rh> | prof save | prof defaults
static void prof_cmd(const char *s, struct strbuf *b)
{
    char w[10], a[4], n[8], t[6], m[6], r[4];
    s = str_word(s, w, sizeof(w));
    if (str_eq(w, "list")) {
        for (unsigned i = 0; i < PROFILE_COUNT; i++)
            prof_line(i);
        sb_str(b, "ok prof");
    } else if (str_eq(w, "set")) {
        s = str_word(s, a, sizeof(a));
        s = str_word(s, n, sizeof(n));
        s = str_word(s, t, sizeof(t));
        s = str_word(s, m, sizeof(m));
        str_word(s, r, sizeof(r));
        const char *why = "";
        if (a[0] && r[0] && profile_set((unsigned) str_int(a), n, (unsigned) str_int(t), (unsigned) str_int(m), (unsigned) str_int(r), &why)) {
            prof_line((unsigned) str_int(a));
            sb_str(b, "ok prof set (not saved)");
        } else {
            sb_str(b, "err ");
            sb_str(b, why[0] ? why : "usage: prof set <0-9> <name> <C> <min> <rh>");
        }
    } else if (str_eq(w, "save")) {
        sb_str(b, profiles_save() ? "ok prof saved" : "err prof save failed");
    } else if (str_eq(w, "defaults")) {
        profiles_defaults();
        sb_str(b, "ok prof defaults (not saved)");
    } else {
        sb_str(b, "err usage: prof list|set|save|defaults");
    }
}
#endif

static void cmd(const char *s)
{
    char w[16], out[96];
    struct strbuf b = {out, 0, sizeof(out)};
    out[0] = 0;
    s = str_word(s, w, sizeof(w));
    if (str_eq(w, "ping")) {
        sb_str(&b, "ok pong");
    } else if (str_eq(w, "status")) {
        sb_str(&b, "ok fw=" FW_VERSION " heaters=" HEATERS " uptime_ms=");
        sb_int(&b, (int32_t) millis());
    } else if (str_eq(w, "fan")) {
        char a[8], p[8];
        s = str_word(s, a, sizeof(a));
        str_word(s, p, sizeof(p));
        int32_t f = str_int(a), pct = str_int(p);
        if ((f == 1 || f == 2) && pct >= 0 && pct <= 100 && p[0]) {
            fan_set((unsigned) f - 1, (unsigned) pct);
            sb_str(&b, "ok fan");
        } else {
            sb_str(&b, "err usage: fan <1|2> <0-100>");
        }
#if CONFIG_HEATERS
    } else if (str_eq(w, "dry") || str_eq(w, "keepdry")) {
        // dry <chamber 1|2> <profile 0-9> | keepdry <chamber 1|2> <profile 0-9> [rh %]
        char c[4], p[4], r[4];
        s = str_word(s, c, sizeof(c));
        s = str_word(s, p, sizeof(p));
        str_word(s, r, sizeof(r));
        const char *why = "";
        bool kd = str_eq(w, "keepdry");
        if (c[0] && p[0] && dryer_start((unsigned) str_int(c) - 1u, (unsigned) str_int(p), kd, r[0] ? (unsigned) str_int(r) : 0, &why)) {
            sb_str(&b, kd ? "ok keepdry" : "ok dry");
        } else {
            sb_str(&b, "err dry: ");
            sb_str(&b, why[0] ? why : "usage: dry <1|2> <0-9> | keepdry <1|2> <0-9> [rh]");
        }
    } else if (str_eq(w, "stop")) {
        // stop [chamber 1|2]: both when omitted
        char c[4];
        str_word(s, c, sizeof(c));
        if (!c[0] || str_eq(c, "1")) dryer_stop(0);
        if (!c[0] || str_eq(c, "2")) dryer_stop(1);
        sb_str(&b, "ok stopped");
    } else if (str_eq(w, "room")) {
        // room <temp 0.01 C> <rh 0.01 %>, e.g. "room 2350 4120"
        char t[8], r[8];
        s = str_word(s, t, sizeof(t));
        str_word(s, r, sizeof(r));
        int32_t tc = str_int(t), rc = str_int(r);
        if (t[0] && r[0] && tc > -2000 && tc < 6000 && rc >= 0 && rc <= 10000) {
            dryer_set_room(tc, rc);
            sb_str(&b, "ok room");
        } else {
            sb_str(&b, "err usage: room <0.01 C> <0.01 %RH>");
        }
    } else if (str_eq(w, "prof")) {
        prof_cmd(s, &b);
#endif
    } else if (str_eq(w, "vent")) {
        // vent <chamber 1|2> <vent 1|2> <open|close>
        char c[4], v[4], d[8];
        s = str_word(s, c, sizeof(c));
        s = str_word(s, v, sizeof(v));
        str_word(s, d, sizeof(d));
        const char *why = "usage: vent <1|2> <1|2> <open|close>";
        bool open = str_eq(d, "open");
        if ((open || str_eq(d, "close")) &&
            vent_pulse((unsigned) str_int(c) - 1u, (unsigned) str_int(v) - 1u, open, &why))
            sb_str(&b, "ok vent");
        else {
            sb_str(&b, "err vent: ");
            sb_str(&b, why);
        }
    } else if (str_eq(w, "lcd")) {
        lcd_cmd(s, &b);
    } else if (str_eq(w, "reset")) {
        uart_puts("ok reset\n");
        for (volatile int i = 0; i < 100000; i++)
            ;
        SCB_AIRCR = 0x05FA0004u;
    } else {
        sb_str(&b, "err unknown command");
    }
    send(&b);
}

void proto_poll(void)
{
    char c;
    while (uart_getc(&c)) {
        if ((unsigned char) c >= 0x80)
            continue;
        if (c == '\r' || c == '\n') {
            line[line_len] = 0;
            if (line_len)
                cmd(line);
            line_len = 0;
        } else if (line_len + 1 < sizeof(line)) {
            line[line_len++] = c;
        }
    }
}

void proto_telemetry(void)
{
    // Results of the measurement started one period ago, then start the next.
    gxht30_read(GXHT30_ADDR_CH1, &sens[0]);
    gxht30_read(GXHT30_ADDR_CH2, &sens[1]);
    gxht30_start(GXHT30_ADDR_CH1);
    gxht30_start(GXHT30_ADDR_CH2);

#if !CONFIG_HEATERS
    if (lcd_auto) {
        for (unsigned ch = 0; ch < 2; ch++) {
            int t = sens[ch].ok ? (int) ((sens[ch].temp_centi + 50) / 100) : -1;
            int h = sens[ch].ok ? (int) ((sens[ch].rh_centi + 50) / 100) : -1;
            lcd_num2(ch, LCD_AIR_TENS, t);
            lcd_num2(ch, LCD_HUM_TENS, h);
            lcd_num2(ch, LCD_SET_TENS, -1);
            lcd_text(ch, "OFF");  // heaters are compiled out
            lcd_time(ch, -1);
            lcd_icon(ch, LCD_ICON3, true);   // % HU
            lcd_icon(ch, LCD_ICON10, true);  // °C TT
            lcd_icon(ch, LCD_ICON13, true);  // °C CT
            lcd_icon(ch, LCD_ICON18, true);  // time colon
        }
        lcd_shared_pair(true);  // frames, badges, row icons
        for (unsigned i = 0; i < LCD_SHARED_BAR; i++)
            lcd_shared_bar(i, true);  // key symbols
        lcd_flush();
    }
#endif

    char out[320];
    struct strbuf b = {out, 0, sizeof(out)};
    out[0] = 0;
    sb_str(&b, "tel ms=");
    sb_int(&b, (int32_t) millis());
    for (int ch = 0; ch < 2; ch++) {
        sb_str(&b, ch ? " c2t=" : " c1t=");
        if (sens[ch].ok) sb_fixed(&b, sens[ch].temp_centi); else sb_str(&b, "nan");
        sb_str(&b, ch ? " c2rh=" : " c1rh=");
        if (sens[ch].ok) sb_fixed(&b, sens[ch].rh_centi); else sb_str(&b, "nan");
    }
    sb_str(&b, " th1=");
    sb_int(&b, adc_read(TH_ADC, TH_A_CH));
    sb_str(&b, " th2=");
    sb_int(&b, adc_read(TH_ADC, TH_B_CH));
    sb_str(&b, " hall=");
    for (unsigned i = 0; i < 4; i++) {
        if (i)
            sb_str(&b, ",");
        sb_int(&b, adc_read(HALL_ADC, HALL_FIRST_CH + i));
    }
    sb_str(&b, " fan1=");
    sb_int(&b, (int32_t) fan_get(0));
    sb_str(&b, " fan2=");
    sb_int(&b, (int32_t) fan_get(1));
    sb_str(&b, " tach1=");
    sb_int(&b, (int32_t) tach_rate(0));
    sb_str(&b, " tach2=");
    sb_int(&b, (int32_t) tach_rate(1));
    sb_str(&b, " tedge=");
    sb_int(&b, (int32_t) touch_edges());
    sb_str(&b, " tfail=");
    sb_int(&b, (int32_t) touch_fails());
#if CONFIG_HEATERS
    for (unsigned t = 0; t < 2; t++) {
        int32_t dc = thermistor_dc(t);
        sb_str(&b, t ? " th2c=" : " th1c=");
        if (dc == INT32_MIN) sb_str(&b, "nan"); else sb_fixed(&b, dc * 10);
    }
#endif
    send(&b);
#if CONFIG_HEATERS
    // One status line per chamber:
    // ch=<1|2> st=<state> kd=<0|1> p=<idx> name=<name> t=<C> rh=<%> left=<s> duty=<%> vents=<oo|cc|..> fault=<code|->
    for (unsigned ch = 0; ch < 2; ch++) {
        struct dryer_status st;
        dryer_status(ch, &st);
        const struct profile *p = profile_get(st.profile);
        char o[160];
        struct strbuf d = {o, 0, sizeof(o)};
        o[0] = 0;
        sb_str(&d, "chs ch=");
        sb_int(&d, (int32_t) ch + 1);
        sb_str(&d, " st=");
        sb_str(&d, dryer_state_name(st.state));
        sb_str(&d, " kd=");
        sb_int(&d, st.keepdry);
        sb_str(&d, " p=");
        sb_int(&d, (int32_t) st.profile);
        sb_str(&d, " name=");
        sb_str(&d, p ? p->name : "-");
        sb_str(&d, " t=");
        sb_int(&d, (int32_t) st.target_c);
        sb_str(&d, " rh=");
        sb_int(&d, (int32_t) st.rh_target);
        sb_str(&d, " left=");
        sb_int(&d, (int32_t) st.left_s);
        sb_str(&d, " duty=");
        sb_int(&d, (int32_t) st.duty);
        sb_str(&d, " vents=");
        sb_str(&d, st.vent_open[0] ? "o" : "c");
        sb_str(&d, st.vent_open[1] ? "o" : "c");
        if (st.vent_fault)
            sb_str(&d, "!");
        sb_str(&d, " ah=");
        if (st.ah_mg >= 0) sb_fixed(&d, st.ah_mg / 10); else sb_str(&d, "nan");
        sb_str(&d, " ref=");
        if (st.ah_ref_mg >= 0) sb_fixed(&d, st.ah_ref_mg / 10); else sb_str(&d, "nan");
        sb_str(&d, st.ref_is_room ? " refsrc=room" : " refsrc=chamber");
        sb_str(&d, " fault=");
        sb_str(&d, st.fault ? st.fault : "-");
        send(&d);
    }
#endif
}

bool proto_lcd_auto(void) { return lcd_auto; }

void proto_touch(void)
{
    struct key_event ev;
    if (!touch_poll(&ev))
        return;
    char out[72];
    struct strbuf b = {out, 0, sizeof(out)};
    out[0] = 0;
    sb_str(&b, "key k=");
    sb_int(&b, (int32_t) ev.key);
    sb_str(&b, " long=");
    sb_int(&b, ev.is_long);
    sb_str(&b, " raw=");
    sb_hex(&b, ev.raw, 2);
    if (!ev.is_long) {
        const struct touch_stats *t = touch_last_stats();
        sb_str(&b, " pulses=");
        sb_int(&b, (int32_t) t->pulses);
        sb_str(&b, " ms=");
        sb_int(&b, (int32_t) t->duration_ms);
        sb_str(&b, " gap=");
        sb_int(&b, (int32_t) t->max_gap_ms);
    }
    send(&b);
#if CONFIG_HEATERS
    ui_key(&ev);
#endif
}
