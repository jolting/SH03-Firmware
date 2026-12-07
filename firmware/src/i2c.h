// Polled I2C master on I2C1 (PB10 SCL, PB11 SDA), 100 kHz, with timeouts.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
void i2c_init(void);
bool i2c_write(uint8_t addr7, const uint8_t *buf, size_t n);
bool i2c_read(uint8_t addr7, uint8_t *buf, size_t n);
