// XW05A touch keys. While a key is touched, the controller pulses PA3 low
// repeatedly (measured 2026-12-07: 7-14 pulses per press) and every read
// returns that key's code; nothing marks the release. So a press starts at the
// first pulse, and the key counts as released once no pulse has come for
// RELEASE_GAP_MS. Codes, as logged per key: E7/EF chamber, F7
// settings, FB up, F9/FD down, FC/FE start-stop.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "touch.h"
#include "board.h"
#include "hal.h"
#include "i2c.h"
#include "sched.h"

#define RELEASE_GAP_MS 350

static volatile uint8_t pending;
static volatile uint32_t edges;
static uint32_t fails;
static enum key held;
static uint8_t held_raw;
static uint32_t held_since, last_pulse, max_gap, pulses;
static bool long_sent;
static struct touch_stats stats;

void EXTI3_IRQHandler(void)
{
    EXTI_PD = 1u << TOUCH_INT_PIN;
    pending = 1;
    edges++;
}

void touch_init(void)
{
    RCU_APB2EN |= RCU_APB2_PA | RCU_APB2_AFIO;
    gpio_mode(TOUCH_INT_PORT, TOUCH_INT_PIN, GPIO_IN_FLOAT);
    AFIO_EXTISS0 &= ~(0xFu << 12);  // EXTI3 <- PA3
    EXTI_FTEN |= 1u << TOUCH_INT_PIN;
    EXTI_INTEN |= 1u << TOUCH_INT_PIN;
    irq_enable(IRQ_EXTI3);
}

static enum key map(uint8_t c)
{
    switch (c) {
    case 0xE7: case 0xEF: return KEY_CHAMBER;
    case 0xF7: return KEY_SETTINGS;
    case 0xFB: return KEY_UP;
    case 0xF9: case 0xFD: return KEY_DOWN;
    case 0xFC: case 0xFE: return KEY_START;
    default: return KEY_NONE;
    }
}

uint32_t touch_edges(void) { return edges; }
uint32_t touch_fails(void) { return fails; }

const struct touch_stats *touch_last_stats(void) { return &stats; }

static bool finish(struct key_event *ev, uint32_t now)
{
    enum key k = held;
    held = KEY_NONE;
    stats.pulses = pulses;
    stats.duration_ms = last_pulse - held_since;
    stats.max_gap_ms = max_gap;
    (void) now;
    if (long_sent)
        return false;
    ev->key = k;
    ev->is_long = false;
    ev->raw = held_raw;
    return true;
}

bool touch_poll(struct key_event *ev)
{
    uint32_t now = millis();
    if (pending) {
        pending = 0;
        uint8_t c;
        if (!i2c_read(XW05A_ADDR, &c, 1)) {
            fails++;
        } else {
            enum key k = map(c);
            if (k != KEY_NONE) {
                if (held != KEY_NONE && k != held) {
                    // a different key: end the old press first
                    bool r = finish(ev, now);
                    held = k; held_raw = c; held_since = last_pulse = now;
                    max_gap = 0; pulses = 1; long_sent = false;
                    return r;
                }
                if (held == KEY_NONE) {
                    held = k; held_raw = c; held_since = now;
                    max_gap = 0; pulses = 0; long_sent = false;
                } else if (now - last_pulse > max_gap) {
                    max_gap = now - last_pulse;
                }
                last_pulse = now;
                pulses++;
            } else if (held != KEY_NONE) {
                return finish(ev, now);  // an explicit "no key" code, if the chip sends one
            }
        }
    }
    if (held != KEY_NONE) {
        if (now - last_pulse >= RELEASE_GAP_MS)
            return finish(ev, now);
        if (!long_sent && now - held_since >= TOUCH_LONG_MS) {
            long_sent = true;
            ev->key = held;
            ev->is_long = true;
            ev->raw = held_raw;
            return true;
        }
    }
    return false;
}
