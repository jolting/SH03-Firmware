// Heater pins forced off. Used at reset, in fault handlers, and by heater.c.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "heater_guard.h"
#include "board.h"
#include "hal.h"

void heaters_force_off(void)
{
    RCU_APB2EN |= RCU_APB2_PB;
    // Set the level first, then make the pins outputs: no glitch high.
    gpio_low(HEATER_PORT, HEATER_A_PIN);
    gpio_low(HEATER_PORT, HEATER_B_PIN);
    gpio_mode(HEATER_PORT, HEATER_A_PIN, GPIO_OUT_PP);
    gpio_mode(HEATER_PORT, HEATER_B_PIN, GPIO_OUT_PP);
}
