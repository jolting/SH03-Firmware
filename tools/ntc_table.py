#!/usr/bin/env python3
"""Print the heater NTC table for firmware/src/heater.c.

Model: a generic 100 kOhm (25 C) NTC with beta 4092, from the ADC input to
ground, with a 10 kOhm pull-up to the 3.3 V ADC reference; 12-bit ADC.
Points at -20, -10, ... 190 C and 199 C.
"""
# Copyright (C) 2026  Hunter Laux
#
# This file may be distributed under the terms of the GNU GPLv3 license.

import math

R25 = 100e3
BETA = 4092
R_PULLUP = 10e3


def adc(t_c):
    r = R25 * math.exp(BETA * (1 / (t_c + 273.15) - 1 / 298.15))
    return round(4095 * r / (r + R_PULLUP))


temps = list(range(-20, 200, 10)) + [199]
vals = [adc(t) for t in temps]
for i in range(0, len(vals), 12):
    print("    " + " ".join(f"{v}," for v in vals[i:i + 12]))
