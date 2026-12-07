// Thermistors (ADC0 IN4/IN5) and actuator hall sensors (ADC2 IN10-13), polled.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdint.h>
void adc_init(void);
uint16_t adc_read(uint32_t adc, unsigned channel);  // 12-bit raw
