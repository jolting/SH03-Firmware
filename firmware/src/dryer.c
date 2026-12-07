// Drying controller, see dryer.h.
//
// Control: PI on the chamber air temperature (GXHT30), output = heater duty
// request; heater.c applies the interlocks and the NTC throttling. While a
// chamber heats, its fan runs at 100 % (needed for a valid tach reading).
//
// Keep-dry: wait with everything off; when the chamber humidity, measured
// cool after a settle time, rises above the target, run one drying cycle
// (profile temperature, at most KD_CYCLE_MIN), cool down, and wait again.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "dryer.h"
#include "fans.h"
#include "humidity.h"
#include "heater.h"
#include "profiles.h"
#include "proto.h"
#include "sched.h"
#include "vent.h"

#if !CONFIG_HEATERS
#error "dryer.c is only built with CONFIG_HEATERS=1"
#endif

#define KP_DIV          10     // duty % = err(0.01 C) / 10  -> 10 % per C
#define KI_DIV          5      // integral (0.001 %) += err(0.01 C) / 5 per s
#define VENT_OPEN_BAND  100    // open vents within 1 C of target
#define OVER_TARGET_CC  1000   // fault if air > target + 10 C
#define NOHEAT_WINDOW_S 600    // heating-failure check window
#define NOHEAT_RISE_CC  100    // must rise at least 1 C per window...
#define NOHEAT_BELOW_CC 300    // ...while more than 3 C below target
#define COOLDOWN_S      120
#define KD_SETTLE_S     600    // after cool-down, before reading humidity
#define KD_CYCLE_MIN    120

// Vents while drying (humidity control). Water content (absolute humidity)
// is compared with a reference: the room's, when the C6 has sent a recent
// "room" reading, otherwise the level the chamber flushed down to the last
// time the vents were open.
#define VENT_MARGIN_MG   1500   // open when 1.5 g/m3 above the reference
#define VENT_FLAT_MG     150    // open vents: close once AH falls < 0.15 g/m3/min
#define VENT_MIN_OPEN_S  90
#define VENT_MAX_OPEN_S  600
#define VENT_MIN_SHUT_S  120
#define ROOM_VALID_S     600
#define AH_HIST          7      // samples every 10 s -> 60 s of history

struct chamber {
    enum dryer_state st;
    bool keepdry;
    unsigned profile, target_c, rh_target;
    uint32_t minutes;
    uint32_t end_s;          // drying end (uptime s), 0 = not counting
    uint32_t phase_s;        // phase start (uptime s)
    int32_t integ;           // 0.001 %
    uint32_t check_s;        // heating-failure window start
    int32_t check_air;
    const char *fault;
    bool vents_open;         // commanded while drying
    uint32_t vent_s;         // last vent change
    int32_t ah_ref;          // learned reference, mg/m3 (-1 = none)
    int32_t ah_hist[AH_HIST];
    uint32_t ah_hist_s;
    int32_t ah;              // last chamber AH, mg/m3 (-1 = none)
};
static struct chamber c[2];
static int32_t room_ah = -1;  // mg/m3
static uint32_t room_s;

void dryer_set_room(int32_t t_centi, int32_t rh_centi)
{
    room_ah = abs_humidity_mg(t_centi, rh_centi);
    room_s = millis() / 1000u;
}

static bool room_valid(void) { return room_ah >= 0 && millis() / 1000u - room_s < ROOM_VALID_S; }

static uint32_t now_s(void) { return millis() / 1000u; }

const char *dryer_state_name(enum dryer_state s)
{
    switch (s) {
    case DRYER_IDLE: return "IDLE";
    case DRYER_HEATUP: return "HEAT";
    case DRYER_DRYING: return "DRY";
    case DRYER_COOLDOWN: return "COOL";
    case DRYER_KD_WAIT: return "KDWAIT";
    case DRYER_FAULT: return "FAULT";
    }
    return "?";
}

static void enter(unsigned ch, enum dryer_state st)
{
    struct chamber *k = &c[ch];
    k->st = st;
    k->phase_s = now_s();
    switch (st) {
    case DRYER_IDLE:
        heater_set(ch, 0);
        fan_set(ch, 0);
        vent_request(ch, false);
        k->end_s = 0;
        break;
    case DRYER_HEATUP:
        k->integ = 0;
        k->check_s = now_s();
        proto_chamber_temp(ch, &k->check_air);
        fan_set(ch, 100);
        vent_request(ch, false);
        break;
    case DRYER_DRYING:
        fan_set(ch, 100);
        vent_request(ch, true);  // first purge, then humidity control
        k->vents_open = true;
        k->vent_s = now_s();
        k->ah_ref = -1;
        k->ah_hist_s = 0;
        break;
    case DRYER_COOLDOWN:
    case DRYER_FAULT:
        heater_set(ch, 0);
        fan_set(ch, 100);
        vent_request(ch, false);
        k->end_s = 0;
        break;
    case DRYER_KD_WAIT:
        heater_set(ch, 0);
        fan_set(ch, 0);
        vent_request(ch, false);
        k->end_s = 0;
        break;
    }
}

static void do_fault(unsigned ch, const char *why)
{
    if (!c[ch].fault)
        c[ch].fault = why;
    enter(ch, DRYER_FAULT);
}

void dryer_init(void)
{
    for (unsigned ch = 0; ch < 2; ch++) {
        c[ch].st = DRYER_IDLE;
        c[ch].fault = 0;
        c[ch].ah_ref = -1;  // no reference until the vents have flushed once
        c[ch].ah = -1;
        heater_set(ch, 0);
        vent_request(ch, false);  // start sealed
    }
}

bool dryer_start(unsigned ch, unsigned profile, bool keepdry, unsigned rh, const char **why)
{
    const struct profile *p = profile_get(profile);
    if (ch > 1 || !p) {
        *why = "usage: dry <1|2> <profile 0-9> | keepdry <1|2> <profile 0-9> [rh %]";
        return false;
    }
    if (c[ch].st == DRYER_FAULT) {
        *why = "fault; stop first";
        return false;
    }
    if (rh && (rh < PROFILE_MIN_RH || rh > PROFILE_MAX_RH)) {
        *why = "rh must be 5-60 %";
        return false;
    }
    struct chamber *k = &c[ch];
    heater_clear(ch);
    k->fault = 0;
    k->keepdry = keepdry;
    k->profile = profile;
    k->target_c = p->temp_c;
    k->rh_target = rh ? rh : p->rh;
    k->minutes = keepdry ? (p->minutes < KD_CYCLE_MIN ? p->minutes : KD_CYCLE_MIN) : p->minutes;
    if (keepdry) {
        // Start with a cycle only if it is already too humid.
        int32_t rhc;
        if (proto_chamber_rh(ch, &rhc) && rhc <= (int32_t) k->rh_target * 100) {
            enter(ch, DRYER_KD_WAIT);
            k->phase_s = now_s() - KD_SETTLE_S;  // already cool: check now
            return true;
        }
    }
    k->end_s = now_s() + k->minutes * 60u;
    enter(ch, DRYER_HEATUP);
    return true;
}

void dryer_stop(unsigned ch)
{
    if (ch > 1)
        return;
    c[ch].keepdry = false;
    c[ch].fault = 0;
    heater_clear(ch);
    bool was_hot = c[ch].st == DRYER_HEATUP || c[ch].st == DRYER_DRYING || c[ch].st == DRYER_FAULT;
    enter(ch, was_hot ? DRYER_COOLDOWN : DRYER_IDLE);
}

static void control(unsigned ch, int32_t air)
{
    struct chamber *k = &c[ch];
    int32_t err = (int32_t) k->target_c * 100 - air;
    int32_t p = err / KP_DIV;
    int32_t duty = p + k->integ / 1000;
    // Integrate only when it does not push further into saturation.
    if (!((duty >= HEATER_MAX_DUTY && err > 0) || (duty <= 0 && err < 0)))
        k->integ += err / KI_DIV;
    if (k->integ < 0) k->integ = 0;
    if (k->integ > HEATER_MAX_DUTY * 1000) k->integ = HEATER_MAX_DUTY * 1000;
    duty = p + k->integ / 1000;
    if (duty < 0) duty = 0;
    if (duty > HEATER_MAX_DUTY) duty = HEATER_MAX_DUTY;
    heater_set(ch, (unsigned) duty);
}

static void vent_control(unsigned ch, int32_t ah)
{
    struct chamber *k = &c[ch];
    uint32_t t = now_s();
    // 10 s history for the trend.
    if (!k->ah_hist_s || t - k->ah_hist_s >= 10) {
        if (!k->ah_hist_s)
            for (unsigned i = 0; i < AH_HIST; i++)
                k->ah_hist[i] = ah;
        for (unsigned i = AH_HIST - 1; i > 0; i--)
            k->ah_hist[i] = k->ah_hist[i - 1];
        k->ah_hist[0] = ah;
        k->ah_hist_s = t;
    }
    int32_t ref = room_valid() ? room_ah : k->ah_ref;
    uint32_t since = t - k->vent_s;
    if (k->vents_open) {
        int32_t fall = k->ah_hist[AH_HIST - 1] - ah;  // over the last minute
        bool flat = fall < VENT_FLAT_MG;
        bool flushed = room_valid() && ah <= room_ah + VENT_MARGIN_MG / 2;
        if (since >= VENT_MIN_OPEN_S && (flat || flushed || since >= VENT_MAX_OPEN_S)) {
            k->vents_open = false;
            k->vent_s = t;
            k->ah_ref = ah;  // what the chamber flushed down to
            vent_request(ch, false);
        }
    } else if (since >= VENT_MIN_SHUT_S && ref >= 0 && ah > ref + VENT_MARGIN_MG) {
        k->vents_open = true;
        k->vent_s = t;
        vent_request(ch, true);
    }
}

static void run_chamber(unsigned ch)
{
    struct chamber *k = &c[ch];
    uint32_t t = now_s();
    const char *hf = heater_fault(ch);
    if (hf && k->st != DRYER_FAULT) {
        do_fault(ch, hf);
        return;
    }
    int32_t air = 0, rh = 0;
    bool have_air = proto_chamber_temp(ch, &air);
    bool have_rh = proto_chamber_rh(ch, &rh);
    k->ah = (have_air && have_rh) ? abs_humidity_mg(air, rh) : -1;

    switch (k->st) {
    case DRYER_IDLE:
    case DRYER_FAULT:
        break;
    case DRYER_HEATUP:
    case DRYER_DRYING:
        if (!have_air) { do_fault(ch, "S1 air sensor lost"); return; }
        if (air > (int32_t) k->target_c * 100 + OVER_TARGET_CC) { do_fault(ch, "H2 chamber over target"); return; }
        // Heating failure (manual's H1): far below target and not warming.
        if (air < (int32_t) k->target_c * 100 - NOHEAT_BELOW_CC) {
            if (t - k->check_s >= NOHEAT_WINDOW_S) {
                if (air - k->check_air < NOHEAT_RISE_CC) { do_fault(ch, "H1 not heating"); return; }
                k->check_s = t;
                k->check_air = air;
            }
        } else {
            k->check_s = t;
            k->check_air = air;
        }
        fan_set(ch, 100);
        control(ch, air);
        if (k->st == DRYER_HEATUP && air >= (int32_t) k->target_c * 100 - VENT_OPEN_BAND)
            enter(ch, DRYER_DRYING);
        else if (k->st == DRYER_DRYING && k->ah >= 0)
            vent_control(ch, k->ah);
        if (k->end_s && (int32_t) (t - k->end_s) >= 0)
            enter(ch, DRYER_COOLDOWN);
        break;
    case DRYER_COOLDOWN:
        if (t - k->phase_s >= COOLDOWN_S)
            enter(ch, k->keepdry ? DRYER_KD_WAIT : DRYER_IDLE);
        break;
    case DRYER_KD_WAIT:
        if (t - k->phase_s >= KD_SETTLE_S && have_rh && rh > (int32_t) k->rh_target * 100) {
            k->end_s = t + k->minutes * 60u;
            enter(ch, DRYER_HEATUP);
        }
        break;
    }
}

void dryer_task(void)
{
    for (unsigned ch = 0; ch < 2; ch++)
        run_chamber(ch);
}

void dryer_status(unsigned ch, struct dryer_status *st)
{
    const struct chamber *k = &c[ch & 1];
    st->state = k->st;
    st->keepdry = k->keepdry;
    st->profile = k->profile;
    st->target_c = k->target_c;
    st->rh_target = k->rh_target;
    uint32_t t = now_s();
    st->left_s = (k->end_s && (int32_t) (k->end_s - t) > 0) ? k->end_s - t : 0;
    st->duty = heater_duty(ch);
    st->fault = k->fault;
    st->vent_open[0] = vent_is_open(ch, 0);
    st->vent_open[1] = vent_is_open(ch, 1);
    st->vent_fault = vent_fault(ch);
    st->ah_mg = k->ah;
    st->ah_ref_mg = room_valid() ? room_ah : k->ah_ref;
    st->ref_is_room = room_valid();
}
