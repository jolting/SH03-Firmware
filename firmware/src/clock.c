// System clock setup.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "clock.h"
#include "board.h"

unsigned clock_sys_hz = 8000000u, clock_apb1_hz = 8000000u, clock_apb2_hz = 8000000u;

bool clock_init(void)
{
    RCU_CTL |= RCU_CTL_HXTALEN;
    for (unsigned i = 0; !(RCU_CTL & RCU_CTL_HXTALSTB); i++)
        if (i > 200000u)
            return false;  // stay on the internal 8 MHz oscillator

    FMC_WS = (FMC_WS & ~7u) | 2u;  // 2 wait states for 72 MHz
    // AHB /1, APB2 /1, APB1 /2, ADC /6 (12 MHz), PLL source HXTAL, PLLMF x9
    uint32_t cfg = RCU_CFG0;
    cfg &= ~((0xFu << 4) | (7u << 8) | (7u << 11) | (3u << 14) | (1u << 16) | (1u << 17) |
             (0xFu << 18) | (1u << 27) | (1u << 30));
    cfg |= (4u << 8) | (2u << 14) | (1u << 16) | (7u << 18);
    RCU_CFG0 = cfg;
    RCU_CTL |= RCU_CTL_PLLEN;
    while (!(RCU_CTL & RCU_CTL_PLLSTB))
        ;
    RCU_CFG0 = (RCU_CFG0 & ~3u) | 2u;  // switch to PLL
    while (((RCU_CFG0 >> 2) & 3u) != 2u)
        ;
    clock_sys_hz = SYSCLK_HZ;
    clock_apb1_hz = APB1_HZ;
    clock_apb2_hz = APB2_HZ;
    return true;
}
