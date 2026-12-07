# SH03-Firmware

Custom firmware and an ESP32-C6 companion for the **Sovol / Comgrow SH03**
dual-chamber filament dryer.

> **Experimental.** This firmware controls a mains-powered heater and has
> only had a few supervised test runs. Stay with the dryer while it runs, and
> don't leave it unattended. It is provided as-is, without warranty; anything
> you do with it is at your own risk. See [NOTICE](NOTICE).

Goals:

1. **ESP32-C6 companion:** a Seeed XIAO ESP32C6 inside the dryer, on Wi-Fi,
   running ESPHome for Home Assistant.
2. **Reprogramming over Wi-Fi:** the C6 has SWD access to the dryer's
   GD32F303. It backs up, verifies and rewrites the dryer firmware with the
   case closed.
3. **Our own dryer firmware:** fully custom GD32 firmware. Drying, profiles,
   keep-dry, the vents, the panel and all heater protection run on the GD32
   itself, so the dryer works without Wi-Fi. The C6 adds Home Assistant
   control and remote updates.

## Status

| Part | State |
|---|---|
| C6 ↔ GD32 SWD link: backups, verified flashing | working |
| **Our GD32 firmware** ([firmware/](firmware/)): drying with profiles, keep-dry, humidity-controlled vents, panel UI | working, early: first supervised runs on 2026-12-07 |
| Home Assistant control of our firmware (profiles, start/stop, keep-dry, live readings, profile editor) | working |
| Hardware map: pins, LCD, vents, sensors | done: [WIRING](docs/WIRING.md), [HARDWARE-MAP](docs/HARDWARE-MAP.md), [LCD-MAP](docs/LCD-MAP.md), [VENTS](docs/VENTS.md) |
| Klipper MCU support | later |

**New here?** Start with [docs/GETTING-STARTED.md](docs/GETTING-STARTED.md).
Then the [user guide](docs/USER-GUIDE.md) covers the panel keys, Home
Assistant, profiles, keep-dry and fault codes. All documents are listed in
[docs/README.md](docs/README.md).

## Hardware

- **Dryer:** SH03, screen board `SJ_GZH_PM_V1.2`, MCU **GD32F303RC** (LQFP64).
- **Companion:** Seeed **XIAO ESP32C6**.

| XIAO | Screen board | Purpose |
|---|---|---|
| D0 (GPIO0) | P1 CK | SWD clock |
| D1 (GPIO1) | P1 IO | SWD data |
| D6 (GPIO16) | J3 RX | UART to the dryer |
| D7 (GPIO17) | J3 TX | UART from the dryer |
| GND | J3 GND | common ground |
| 3V3 | J3 3V3 | power from the dryer |

P1 3V3 stays unconnected. Keep the SWD wires short; the C6 drives them at its
weakest pin strength to avoid ringing. Mounting the XIAO outside the case
through a small hole is recommended: inside, its chip reached 63–66 °C
during drying runs.

Our wiring and connector pinouts: [docs/WIRING.md](docs/WIRING.md). For the
teardown, board photos and the SH03 manual, see
speed007's [sovol-sh03-dryer](https://github.com/speed007/sovol-sh03-dryer)
([wiring](https://github.com/speed007/sovol-sh03-dryer/blob/main/docs/WIRING.md),
[flashing](https://github.com/speed007/sovol-sh03-dryer/blob/main/docs/FLASHING.md),
[protocol notes](https://github.com/speed007/sovol-sh03-dryer/blob/main/docs/PROTOCOL.md)).

## Getting started

The full walk-through, including wiring and troubleshooting, is in
[docs/GETTING-STARTED.md](docs/GETTING-STARTED.md). In short:

1. **Flash the C6 once over USB.** After that, updates go over Wi-Fi.

   ```bash
   cd esphome
   cp secrets.yaml.example secrets.yaml   # Wi-Fi, API key, web login
   esphome run sh03-dryer-xiao-c6.yaml
   ```

2. **Back up the dryer firmware** (read-only; the dryer keeps running):

   ```bash
   tools/backup_dryer.sh sh03-dryer.local
   ```

   This downloads the flash twice, checks that both copies match, and saves
   `dumps/sh03_backup_<date>.bin`. Keep a copy somewhere safe. Flashing stays locked
   until two identical backups have been taken since the C6 booted.

3. **Install our firmware.** Build it (needs `arm-none-eabi-gcc`) and flash
   it through the C6:

   ```bash
   make -C firmware CONFIG_HEATERS=1
   tools/flash_dryer.sh firmware/build/sh03.bin
   ```

   The C6 halts the dryer's MCU with the heater pins forced low, writes and
   verifies every page, then resets it. To go back to the original
   firmware, flash your backup the same way:
   `tools/flash_dryer.sh dumps/sh03_backup_<date>.bin`.

## Repository layout

```
esphome/    C6 config (base + packages/) and the sh03_swd component (SWD backup/flash)
firmware/   our GD32 firmware (bare metal C)
tools/      backup_dryer.sh, flash_dryer.sh
docs/       user guide, getting started, architecture, hardware notes (index: docs/README.md)
dumps/      your firmware backups: git-ignored, never commit them
```

## Roadmap

1. Longer supervised runs, at the higher temperatures (ABS/PA at 75 °C) too.
   Tune the vent control with real wet filament.
2. Schedules, and Spoolman / Klipper hooks through Home Assistant.
3. **Klipper MCU support, later.** The ESP32 isn't a good Klipper MCU, so that
   would mean a different MCU on USB, and a small USB opening in the
   enclosure.

## Credits

Thanks to **speed007** for
[sovol-sh03-dryer](https://github.com/speed007/sovol-sh03-dryer). Their
teardown, photos, connector notes and the SH03 manual are this project's
hardware reference. All code here is our own; see [NOTICE](NOTICE).

## Notice

Not affiliated with Sovol, Comgrow or GigaDevice. No vendor firmware is
included; see [NOTICE](NOTICE). The SH03 is a mains-powered heating appliance.
This project is provided as-is, without warranty, and anything you do with it
is at your own risk.

## Licence

**GNU GPL v3** ([LICENSE](LICENSE)), the same licence as Klipper, so code can
move between this project and Klipper's MCU side. Every source file carries
the notice "This file may be distributed under the terms of the GNU GPLv3
license".

Copyright (C) 2026 Hunter Laux.
