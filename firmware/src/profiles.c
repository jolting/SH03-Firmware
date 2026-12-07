// Drying profiles, persisted in the last flash page (0x0803F800).
//
// Page layout: u32 magic, u32 version, PROFILE_COUNT records, u32 checksum
// over everything before it. A bad magic or checksum falls back to defaults.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "profiles.h"
#include "flash.h"
#include "util.h"

#define STORE_ADDR  0x0803F800u
#define STORE_MAGIC 0x50524853u  // "SHRP"
#define STORE_VER   1u

static struct profile table[PROFILE_COUNT];

struct store {
    uint32_t magic, version;
    struct profile p[PROFILE_COUNT];
    uint32_t sum;
};

// Common starting points for these materials; adjust to the filament maker.
static const struct profile defaults[PROFILE_COUNT] = {
    {"PLA", 50, 15, 6 * 60},
    {"PETG", 65, 15, 6 * 60},
    {"ABS", 75, 15, 6 * 60},
    {"ASA", 75, 15, 6 * 60},
    {"TPU", 55, 15, 8 * 60},
    {"PA", 75, 10, 12 * 60},
    {"PC", 75, 10, 8 * 60},
    {"PVA", 50, 10, 8 * 60},
    {"PP", 55, 15, 6 * 60},
    {"PET", 65, 15, 6 * 60},
};

static uint32_t checksum(const void *p, uint32_t len)
{
    const uint8_t *b = p;
    uint32_t h = 2166136261u;  // FNV-1a
    while (len--)
        h = (h ^ *b++) * 16777619u;
    return h;
}

static bool valid(const struct profile *p)
{
    if (p->name[PROFILE_NAME_LEN] != 0 || p->name[0] == 0)
        return false;
    return p->temp_c >= PROFILE_MIN_TEMP && p->temp_c <= PROFILE_MAX_TEMP &&
           p->minutes >= 1 && p->minutes <= PROFILE_MAX_MIN &&
           p->rh >= PROFILE_MIN_RH && p->rh <= PROFILE_MAX_RH;
}

void profiles_defaults(void) { memcpy(table, defaults, sizeof(table)); }

void profiles_init(void)
{
    const struct store *s = (const struct store *) STORE_ADDR;
    if (s->magic == STORE_MAGIC && s->version == STORE_VER &&
        s->sum == checksum(s, (uint32_t) ((const uint8_t *) &s->sum - (const uint8_t *) s))) {
        memcpy(table, s->p, sizeof(table));
        for (unsigned i = 0; i < PROFILE_COUNT; i++)
            if (!valid(&table[i]))
                table[i] = defaults[i];
        return;
    }
    profiles_defaults();
}

const struct profile *profile_get(unsigned i) { return i < PROFILE_COUNT ? &table[i] : 0; }

bool profile_set(unsigned i, const char *name, unsigned temp_c, unsigned minutes, unsigned rh, const char **why)
{
    struct profile p;
    memset(&p, 0, sizeof(p));
    unsigned n = 0;
    for (; name[n] && n < PROFILE_NAME_LEN; n++) {
        char c = name[n];
        if (c >= 'a' && c <= 'z')
            c = (char) (c - 'a' + 'A');
        p.name[n] = c;
    }
    p.temp_c = (uint8_t) (temp_c > 255 ? 0 : temp_c);
    p.minutes = (uint16_t) (minutes > 65535u ? 0 : minutes);
    p.rh = (uint8_t) (rh > 255 ? 0 : rh);
    if (i >= PROFILE_COUNT || name[n] != 0 || !valid(&p)) {
        *why = "usage: prof set <0-9> <name 1-4 chars> <35-80 C> <1-2880 min> <5-60 %RH>";
        return false;
    }
    table[i] = p;
    return true;
}

bool profiles_save(void)
{
    static struct store s;  // static: keeps 300+ bytes off the stack
    memset(&s, 0, sizeof(s));
    s.magic = STORE_MAGIC;
    s.version = STORE_VER;
    memcpy(s.p, table, sizeof(table));
    s.sum = checksum(&s, (uint32_t) ((uint8_t *) &s.sum - (uint8_t *) &s));
    uint32_t len = (sizeof(s) + 3u) & ~3u;
    return flash_write_page(STORE_ADDR, &s, len);
}
