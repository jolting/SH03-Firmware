// Fixed board outputs: backlight on, buzzer and vent lines off.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "board.h"
#include "hal.h"

void board_init(void)
{
    RCU_APB2EN |= RCU_APB2_PA | RCU_APB2_PB | RCU_APB2_PC;

    // PB1: backlight enable, push-pull high. Floating, the panel
    // stays lit for a while after reset and then fades out.
    gpio_high(GPIOB_BASE, BACKLIGHT_PIN);
    gpio_mode(GPIOB_BASE, BACKLIGHT_PIN, GPIO_OUT_PP);

    // PB12: buzzer, active high. Off.
    gpio_low(GPIOB_BASE, BUZZER_PIN);
    gpio_mode(GPIOB_BASE, BUZZER_PIN, GPIO_OUT_PP);

    // Latching actuators (2 per chamber, pin pairs to an off-board driver, see
    // docs/HARDWARE-MAP.md). A 65 ms pulse on one line moves a unit;
    // both lines low = no drive, the unit stays where it is.
    static const struct { uint32_t port; uint8_t pin; } act[] = {
        {GPIOB_BASE, 8}, {GPIOB_BASE, 9}, {GPIOA_BASE, 11}, {GPIOA_BASE, 12},
        {GPIOB_BASE, 13}, {GPIOB_BASE, 14}, {GPIOB_BASE, 15}, {GPIOC_BASE, 9},
    };
    for (unsigned i = 0; i < sizeof(act) / sizeof(act[0]); i++) {
        gpio_low(act[i].port, act[i].pin);
        gpio_mode(act[i].port, act[i].pin, GPIO_OUT_PP);
    }
}
