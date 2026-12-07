// FWDGT on the 40 kHz IRC40K: /32 -> 1.25 kHz, reload 1250 -> ~1 s.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "watchdog.h"
#include "gd32f30x.h"

void watchdog_init(void)
{
    FWDGT_CTL = 0x5555;  // unlock PSC/RLD
    while (FWDGT_STAT & 3u)
        ;
    FWDGT_PSC = 3;       // /32
    FWDGT_RLD = 1250;
    FWDGT_CTL = 0xAAAA;  // reload
    FWDGT_CTL = 0xCCCC;  // start
}

void watchdog_feed(void) { FWDGT_CTL = 0xAAAA; }
