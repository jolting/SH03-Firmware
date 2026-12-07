// GXHT30: command 0x2400 (single shot, high repeatability, no stretching),
// 6-byte result with CRC-8 (poly 0x31, init 0xFF).
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "gxht30.h"
#include "i2c.h"

static uint8_t crc8(const uint8_t *d)
{
    uint8_t c = 0xFF;
    for (int i = 0; i < 2; i++) {
        c ^= d[i];
        for (int b = 0; b < 8; b++)
            c = (uint8_t) (c & 0x80 ? (c << 1) ^ 0x31 : c << 1);
    }
    return c;
}

bool gxht30_start(uint8_t addr)
{
    static const uint8_t cmd[2] = {0x24, 0x00};
    return i2c_write(addr, cmd, 2);
}

bool gxht30_read(uint8_t addr, struct gxht30 *out)
{
    uint8_t d[6];
    out->ok = false;
    if (!i2c_read(addr, d, 6) || crc8(d) != d[2] || crc8(d + 3) != d[5])
        return false;
    uint32_t t = (uint32_t) d[0] << 8 | d[1], h = (uint32_t) d[3] << 8 | d[4];
    out->temp_centi = (int32_t) (t * 17500u / 65535u) - 4500;  // -45 + 175 * t / 65535
    out->rh_centi = (int32_t) (h * 10000u / 65535u);
    out->ok = true;
    return true;
}
