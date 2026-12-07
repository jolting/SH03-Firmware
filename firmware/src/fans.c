// TIMER7 is an advanced timer: outputs need CCHP.POEN.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "fans.h"
#include "board.h"
#include "hal.h"

#define T TIMER7_BASE
static unsigned duty[2], floor_pct;

static void apply(unsigned fan)
{
    unsigned p = duty[fan] > floor_pct ? duty[fan] : floor_pct;
    uint32_t cv = p * 10u;  // CAR+1 = 1000
    if (fan == 0)
        TIMER_CH0CV(T) = cv;
    else
        TIMER_CH1CV(T) = cv;
}

void fans_init(void)
{
    RCU_APB2EN |= RCU_APB2_PC | RCU_APB2_TIMER7;
    TIMER_PSC(T) = 71;     // 72 MHz / 72 = 1 MHz
    TIMER_CAR(T) = 999;    // 1 kHz
    TIMER_CH0CV(T) = 0;
    TIMER_CH1CV(T) = 0;
    TIMER_CHCTL0(T) = 0x6868;  // CH0/CH1: PWM mode 0, preload
    TIMER_CHCTL2(T) = 0x0011;  // CH0/CH1 enabled, active high
    TIMER_CCHP(T) = TIMER_CCHP_POEN;
    TIMER_SWEVG(T) = 1;
    TIMER_CTL0(T) = 1u | (1u << 7);  // CEN, ARSE
    gpio_mode(FAN_PORT, FAN_A_PIN, GPIO_AF_PP);
    gpio_mode(FAN_PORT, FAN_B_PIN, GPIO_AF_PP);
}

void fan_set(unsigned fan, unsigned percent)
{
    if (fan > 1)
        return;
    if (percent > 100)
        percent = 100;
    duty[fan] = percent;
    apply(fan);
}

void fan_set_floor(unsigned percent)
{
    floor_pct = percent > 100 ? 100 : percent;
    apply(0);
    apply(1);
}

unsigned fan_get(unsigned fan)
{
    if (fan > 1)
        return 0;
    return duty[fan] > floor_pct ? duty[fan] : floor_pct;
}
