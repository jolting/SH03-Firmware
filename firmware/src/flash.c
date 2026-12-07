// Internal flash writes (GD32F30x FMC, bank 0, 32-bit programming).
// The CPU stalls on flash reads while the FMC is busy; an erase takes tens of
// ms, well inside the 1 s watchdog.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "flash.h"
#include "gd32f30x.h"

static bool wait_done(void)
{
    for (uint32_t i = 0; i < 2000000u; i++) {
        if (!(FMC_STAT0 & FMC_STAT0_BUSY)) {
            uint32_t st = FMC_STAT0;
            FMC_STAT0 = FMC_STAT0_PGERR | FMC_STAT0_WPERR | FMC_STAT0_ENDF;
            return !(st & (FMC_STAT0_PGERR | FMC_STAT0_WPERR));
        }
    }
    return false;
}

bool flash_write_page(uint32_t addr, const void *data, uint32_t len)
{
    if ((addr & (FLASH_PAGE_SIZE - 1)) || (len & 3u) || len > FLASH_PAGE_SIZE)
        return false;
    if (FMC_CTL0 & FMC_CTL0_LK) {
        FMC_KEY0 = 0x45670123u;
        FMC_KEY0 = 0xCDEF89ABu;
    }
    FMC_STAT0 = FMC_STAT0_PGERR | FMC_STAT0_WPERR | FMC_STAT0_ENDF;
    bool ok = true;
    FMC_CTL0 = FMC_CTL0_PER;
    FMC_ADDR0 = addr;
    FMC_CTL0 = FMC_CTL0_PER | FMC_CTL0_START;
    ok = wait_done();
    FMC_CTL0 = 0;
    const uint32_t *w = data;
    for (uint32_t i = 0; ok && i < len / 4u; i++) {
        FMC_CTL0 = FMC_CTL0_PG;
        *(volatile uint32_t *) (addr + 4u * i) = w[i];
        ok = wait_done() && *(volatile uint32_t *) (addr + 4u * i) == w[i];
        FMC_CTL0 = 0;
    }
    FMC_CTL0 = FMC_CTL0_LK;
    return ok;
}
