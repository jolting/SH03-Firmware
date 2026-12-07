// Freestanding helpers.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "util.h"

void *memset(void *d, int c, size_t n)
{
    unsigned char *p = d;
    while (n--)
        *p++ = (unsigned char) c;
    return d;
}

void *memcpy(void *d, const void *s, size_t n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    while (n--)
        *p++ = *q++;
    return d;
}

static void sb_ch(struct strbuf *b, char c)
{
    if (b->len + 1 < b->cap) {
        b->p[b->len++] = c;
        b->p[b->len] = 0;
    }
}

void sb_str(struct strbuf *b, const char *s)
{
    while (*s)
        sb_ch(b, *s++);
}

void sb_int(struct strbuf *b, int32_t v)
{
    char tmp[12];
    int n = 0;
    uint32_t u = v < 0 ? (uint32_t) -(int64_t) v : (uint32_t) v;
    if (v < 0)
        sb_ch(b, '-');
    do {
        tmp[n++] = (char) ('0' + u % 10);
        u /= 10;
    } while (u);
    while (n)
        sb_ch(b, tmp[--n]);
}

void sb_hex(struct strbuf *b, uint32_t v, int digits)
{
    while (digits--)
        sb_ch(b, "0123456789abcdef"[(v >> (4 * digits)) & 0xF]);
}

void sb_fixed(struct strbuf *b, int32_t centi)
{
    if (centi < 0) {
        sb_ch(b, '-');
        centi = -centi;
    }
    sb_int(b, centi / 100);
    sb_ch(b, '.');
    sb_ch(b, (char) ('0' + (centi / 10) % 10));
    sb_ch(b, (char) ('0' + centi % 10));
}

int str_eq(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

const char *str_word(const char *s, char *out, size_t cap)
{
    size_t n = 0;
    while (*s == ' ')
        s++;
    while (*s && *s != ' ' && n + 1 < cap)
        out[n++] = *s++;
    out[n] = 0;
    return s;
}

int32_t str_int(const char *s)
{
    int32_t v = 0, sign = 1;
    if (*s == '-')
        sign = -1, s++;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (*s++ - '0');
    return v * sign;
}
