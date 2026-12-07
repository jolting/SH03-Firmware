# SH03 dryer firmware (GD32F303RC, bare metal)
#
# Copyright (C) 2026  Hunter Laux
#
# This file may be distributed under the terms of the GNU GPLv3 license.

TOOLCHAIN ?= $(HOME)/.local/arm-toolchain/bin/
CROSS     ?= $(TOOLCHAIN)arm-none-eabi-
CC        := $(CROSS)gcc
OBJCOPY   := $(CROSS)objcopy
SIZE      := $(CROSS)size

# Heater control (src/heater.c) for supervised testing only. 0 = heaters are
# never driven (heater.c is not even compiled); 1 = "heat" command with the
# interlocks in heater.h.
CONFIG_HEATERS ?= 0

BUILD := build
SRCS  := $(wildcard src/*.c)
ifneq ($(CONFIG_HEATERS),1)
SRCS  := $(filter-out src/heater.c src/dryer.c src/profiles.c src/flash.c src/ui.c,$(SRCS))
endif
OBJS  := $(SRCS:src/%.c=$(BUILD)/%.o)

ARCH    := -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
CFLAGS  := $(ARCH) -Os -g3 -std=c11 -Wall -Wextra -Werror -ffreestanding \
           -ffunction-sections -fdata-sections -fno-common \
           -DCONFIG_HEATERS=$(CONFIG_HEATERS) -Isrc
LDFLAGS := $(ARCH) -nostdlib -nostartfiles -T gd32f303rc.ld \
           -Wl,--gc-sections -Wl,-Map=$(BUILD)/sh03.map -Wl,--print-memory-usage

all: $(BUILD)/sh03.bin

$(BUILD)/%.o: src/%.c src/*.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/sh03.elf: $(OBJS) gd32f303rc.ld
	$(CC) $(LDFLAGS) $(OBJS) -lgcc -o $@
	$(SIZE) $@

$(BUILD)/sh03.bin: $(BUILD)/sh03.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
