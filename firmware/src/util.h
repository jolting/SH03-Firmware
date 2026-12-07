// Freestanding helpers (no libc).
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stddef.h>
#include <stdint.h>

void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);

// Append-only text buffer with tiny number formatting.
struct strbuf {
    char *p;
    size_t len, cap;
};
void sb_str(struct strbuf *b, const char *s);
void sb_int(struct strbuf *b, int32_t v);
void sb_hex(struct strbuf *b, uint32_t v, int digits);
void sb_fixed(struct strbuf *b, int32_t centi);  // 1234 -> "12.34"
int str_eq(const char *a, const char *b);
const char *str_word(const char *s, char *out, size_t cap);  // next space-separated word
int32_t str_int(const char *s);
