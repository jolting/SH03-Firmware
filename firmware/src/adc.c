// Single software-triggered conversions, 239.5-cycle sample time.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "adc.h"
#include "board.h"
#include "hal.h"

static void adc_setup(uint32_t adc)
{
    ADC_CTL0(adc) = 0;
    ADC_SAMPT0(adc) = 0x00FFFFFFu;  // ch10-17: 239.5 cycles
    ADC_SAMPT1(adc) = 0x3FFFFFFFu;  // ch0-9
    ADC_RSQ0(adc) = 0;              // one conversion
    ADC_CTL1(adc) = ADC_CTL1_ADCON | ADC_CTL1_ETERC | (7u << 17);  // software trigger
    for (volatile int i = 0; i < 1000; i++)
        ;
    ADC_CTL1(adc) |= ADC_CTL1_RSTCLB;
    while (ADC_CTL1(adc) & ADC_CTL1_RSTCLB)
        ;
    ADC_CTL1(adc) |= ADC_CTL1_CLB;
    while (ADC_CTL1(adc) & ADC_CTL1_CLB)
        ;
}

void adc_init(void)
{
    RCU_APB2EN |= RCU_APB2_PA | RCU_APB2_PC | RCU_APB2_ADC0 | RCU_APB2_ADC2;
    gpio_mode(GPIOA_BASE, 4, GPIO_IN_ANALOG);
    gpio_mode(GPIOA_BASE, 5, GPIO_IN_ANALOG);
    for (unsigned p = 0; p < 4; p++)
        gpio_mode(GPIOC_BASE, p, GPIO_IN_ANALOG);
    adc_setup(ADC0_BASE);
    adc_setup(ADC2_BASE);
}

uint16_t adc_read(uint32_t adc, unsigned channel)
{
    ADC_RSQ2(adc) = channel & 0x1Fu;
    ADC_STAT(adc) = 0;
    ADC_CTL1(adc) |= ADC_CTL1_SWRCST;
    for (unsigned i = 0; !(ADC_STAT(adc) & ADC_STAT_EOC); i++)
        if (i > 100000u)
            return 0xFFFF;
    return (uint16_t) ADC_RDATA(adc);
}
