// J3 link to the ESP32-C6: UART3, 115200 8N1, interrupt-driven receive.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdbool.h>
#include <stddef.h>
void uart_init(unsigned baud);
bool uart_getc(char *c);
void uart_write(const char *s, size_t n);
void uart_puts(const char *s);
