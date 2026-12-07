// Internal flash: erase and program one 2 KiB page (settings storage).
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define FLASH_PAGE_SIZE 2048u
// Erase the page at addr (page aligned) and program len bytes (multiple of 4).
bool flash_write_page(uint32_t addr, const void *data, uint32_t len);
