// Small GPIO helpers.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include "gd32f30x.h"

static inline void gpio_mode(uint32_t port, unsigned pin, uint32_t cfg)
{
    volatile uint32_t *ctl = pin < 8 ? &GPIO_CTL0(port) : &GPIO_CTL1(port);
    unsigned sh = (pin & 7u) * 4u;
    *ctl = (*ctl & ~(0xFu << sh)) | (cfg << sh);
}
static inline void gpio_high(uint32_t port, unsigned pin) { GPIO_BOP(port) = 1u << pin; }
static inline void gpio_low(uint32_t port, unsigned pin) { GPIO_BC(port) = 1u << pin; }
static inline bool gpio_read(uint32_t port, unsigned pin) { return (GPIO_ISTAT(port) >> pin) & 1u; }
