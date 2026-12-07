// Panel UI, see ui.h.
//
// Idle chambers show their chosen profile (name, temperature, time); running
// chambers show the run. While the keys are in use, the selected chamber's
// profile name blinks, and while editing, the field being edited blinks.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "ui.h"
#include "buzzer.h"
#include "dryer.h"
#include "lcd.h"
#include "profiles.h"
#include "proto.h"
#include "sched.h"

#if !CONFIG_HEATERS
#error "ui.c is only built with CONFIG_HEATERS=1"
#endif

#define BOTH        2
#define ACTIVE_MS   10000   // highlight / edit timeout after the last key
#define TIME_STEP   30      // minutes per up/down while editing the time

enum edit { ED_NONE, ED_TEMP, ED_TIME };

static unsigned sel;            // 0, 1 or BOTH
static unsigned choice[2];      // profile per chamber
static enum edit edit;
static uint32_t last_key;
static bool key_seen;
static enum dryer_state prev[2];
static bool user_stop[2];

void ui_init(void)
{
    sel = 0;
    choice[0] = choice[1] = 0;
    edit = ED_NONE;
    prev[0] = prev[1] = DRYER_IDLE;
}

static bool in_sel(unsigned ch) { return sel == BOTH || sel == ch; }

static bool is_idle(unsigned ch)
{
    struct dryer_status st;
    dryer_status(ch, &st);
    return st.state == DRYER_IDLE;
}

static void end_edit(void)
{
    if (edit != ED_NONE) {
        edit = ED_NONE;
        profiles_save();
    }
}

static void edit_step(int dir)
{
    unsigned ch = sel;
    const struct profile *p = profile_get(choice[ch]);
    if (!p)
        return;
    int t = p->temp_c, m = p->minutes;
    if (edit == ED_TEMP) {
        t += dir;
        if (t < PROFILE_MIN_TEMP) t = PROFILE_MIN_TEMP;
        if (t > PROFILE_MAX_TEMP) t = PROFILE_MAX_TEMP;
    } else {
        m += dir * TIME_STEP;
        if (m < TIME_STEP) m = TIME_STEP;
        if (m > (int) PROFILE_MAX_MIN) m = (int) PROFILE_MAX_MIN;
    }
    const char *why;
    profile_set(choice[ch], p->name, (unsigned) t, (unsigned) m, p->rh, &why);
}

static void start_or_stop(unsigned ch, bool keepdry)
{
    struct dryer_status st;
    dryer_status(ch, &st);
    const char *why;
    if (st.state == DRYER_IDLE) {
        if (dryer_start(ch, choice[ch], keepdry, 0, &why))
            beep(60, 2);
        else
            beep(400, 1);
    } else if (!keepdry || st.keepdry) {
        user_stop[ch] = true;
        dryer_stop(ch);
        beep(60, 1);
    }
}

void ui_key(const struct key_event *ev)
{
    last_key = millis();
    key_seen = true;
    if (!ev->is_long)
        beep(25, 1);
    switch (ev->key) {
    case KEY_CHAMBER:
        end_edit();
        if (ev->is_long) {
            sel = BOTH;
            beep(25, 2);
        } else {
            sel = sel == 0 ? 1 : 0;
        }
        break;
    case KEY_UP:
    case KEY_DOWN: {
        int dir = ev->key == KEY_UP ? 1 : -1;
        if (edit != ED_NONE) {
            edit_step(dir);
            break;
        }
        for (unsigned ch = 0; ch < 2; ch++)
            if (in_sel(ch) && is_idle(ch))
                choice[ch] = (unsigned) ((int) choice[ch] + dir + PROFILE_COUNT) % PROFILE_COUNT;
        break;
    }
    case KEY_START:
        end_edit();
        for (unsigned ch = 0; ch < 2; ch++)
            if (in_sel(ch))
                start_or_stop(ch, false);
        break;
    case KEY_SETTINGS:
        if (ev->is_long) {
            end_edit();
            beep(25, 3);
            for (unsigned ch = 0; ch < 2; ch++)
                if (in_sel(ch))
                    start_or_stop(ch, true);
        } else if (sel != BOTH && is_idle(sel)) {
            if (edit == ED_NONE) edit = ED_TEMP;
            else if (edit == ED_TEMP) edit = ED_TIME;
            else end_edit();
        }
        break;
    default:
        break;
    }
    ui_task();  // redraw now for a snappy response
}

static void blank(unsigned ch, enum lcd_cell first, unsigned n)
{
    for (unsigned i = 0; i < n; i++)
        lcd_char(ch, (enum lcd_cell) (first + i), LCD_BLANK);
}

// First word of a fault ("H1 not heating" -> "H1").
static void fault_code(const char *f, char *out)
{
    unsigned n = 0;
    while (f && f[n] && f[n] != ' ' && n < 4) {
        out[n] = f[n];
        n++;
    }
    out[n] = 0;
}

static void draw(unsigned ch, bool active, bool blink_off)
{
    struct dryer_status st;
    dryer_status(ch, &st);
    int32_t t, h;
    lcd_num2(ch, LCD_AIR_TENS, proto_chamber_temp(ch, &t) ? (int) ((t + 50) / 100) : -1);
    lcd_num2(ch, LCD_HUM_TENS, proto_chamber_rh(ch, &h) ? (int) ((h + 50) / 100) : -1);
    bool hl = active && in_sel(ch) && blink_off;  // highlight: blank on the off phase

    if (st.state == DRYER_FAULT) {
        char code[5];
        fault_code(st.fault, code);
        if (blink_off) blank(ch, LCD_TEXT0, 4); else lcd_text(ch, code[0] ? code : "Err");
        lcd_num2(ch, LCD_SET_TENS, -1);
        lcd_time(ch, -1);
    } else if (st.state == DRYER_IDLE) {
        const struct profile *p = profile_get(choice[ch]);
        bool editing = active && edit != ED_NONE && sel == ch;
        if (hl && !editing) blank(ch, LCD_TEXT0, 4); else lcd_text(ch, p->name);
        if (editing && edit == ED_TEMP && blink_off) blank(ch, LCD_SET_TENS, 2);
        else lcd_num2(ch, LCD_SET_TENS, (int) p->temp_c);
        if (editing && edit == ED_TIME && blink_off) blank(ch, LCD_HH_TENS, 4);
        else lcd_time(ch, (int) p->minutes);
    } else {
        const struct profile *p = profile_get(st.profile);
        if (hl) blank(ch, LCD_TEXT0, 4); else lcd_text(ch, p ? p->name : "----");
        lcd_num2(ch, LCD_SET_TENS, (int) st.target_c);
        lcd_time(ch, st.left_s ? (int) ((st.left_s + 59u) / 60u) : -1);
    }
    bool running = st.state == DRYER_HEATUP || st.state == DRYER_DRYING;
    lcd_icon(ch, LCD_ICON0, st.keepdry);                 // AUTO
    lcd_icon(ch, LCD_ICON19, st.duty > 0);               // heating + fan
    lcd_icon(ch, LCD_ICON18, !running || (millis() / 1000u) % 2u);  // colon blinks while running
    lcd_icon(ch, LCD_ICON3, true);   // % HU
    lcd_icon(ch, LCD_ICON10, true);  // C TT
    lcd_icon(ch, LCD_ICON13, true);  // C CT
}

static void run_events(void)
{
    for (unsigned ch = 0; ch < 2; ch++) {
        struct dryer_status st;
        dryer_status(ch, &st);
        bool was_running = prev[ch] == DRYER_HEATUP || prev[ch] == DRYER_DRYING;
        if (st.state != prev[ch]) {
            if (st.state == DRYER_FAULT)
                beep(500, 3);
            else if (st.state == DRYER_COOLDOWN && was_running && !user_stop[ch])
                beep(300, 3);  // run finished
            if (st.state == DRYER_IDLE || st.state == DRYER_KD_WAIT)
                user_stop[ch] = false;
            prev[ch] = st.state;
        }
    }
}

void ui_task(void)
{
    uint32_t now = millis();
    bool active = key_seen && now - last_key < ACTIVE_MS;
    if (!active && edit != ED_NONE)
        end_edit();  // timed out: keep (and save) what was set
    run_events();
    if (!proto_lcd_auto())
        return;
    bool blink_off = (now / 400u) % 2u;
    for (unsigned ch = 0; ch < 2; ch++)
        draw(ch, active, blink_off);
    lcd_shared_pair(true);
    for (unsigned i = 0; i < LCD_SHARED_BAR; i++)
        lcd_shared_bar(i, true);
    lcd_flush();
}
