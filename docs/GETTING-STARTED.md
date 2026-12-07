# Getting started

From an unmodified SH03 to one running this project's firmware, with a XIAO
ESP32C6 inside that connects it to Wi-Fi and Home Assistant and can
reprogram it with the case closed.

Read the [notice](#notice) first: this modifies a mains-powered heating
appliance, and the firmware is experimental. Stay with the dryer while it
runs.

## What you need

- **The dryer:** a Sovol / Comgrow **SH03**. This project was developed on
  screen board `SJ_GZH_PM_V1.2` with original firmware V3.5.1.
- **The companion:** a **Seeed XIAO ESP32C6**. Other ESP32-C6 boards would
  need pin changes in the config.
- **For the wiring:** thin hook-up wire, a soldering iron, and a way to fix
  the XIAO inside the case (double-sided tape or a 3D-printed holder).
- **A computer** with Linux, macOS or Windows + WSL, and:
  - Python 3 with [ESPHome](https://esphome.io/) (`pip install esphome`);
  - a USB-C cable for the XIAO's first flash;
  - to build the dryer firmware, the
    [Arm GNU toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)
    (`arm-none-eabi-gcc`). It was developed with 10.3-2021.10. The Makefile
    looks in `~/.local/arm-toolchain/bin/` by default; override it with
    `make TOOLCHAIN=/path/to/bin/`.
- **Optional:** a drill and a grommet, to mount the XIAO outside the case
  (see step 2).
- **Optional:** Home Assistant. Everything also works from the ESPHome web
  page, and drying works without any network at all.

## 1. Open the dryer

Unplug it first. speed007's
[teardown notes and photos](https://github.com/speed007/sovol-sh03-dryer)
show how the case comes apart and where the screen board is. The board has
four headers you will use; [WIRING.md](WIRING.md) has their pinouts.

| Header | Pins |
|---|---|
| **P1** | SWD: 3V3, IO, CK, GND |
| **J3** | UART: 3V3, RX, TX, GND |
| **J1**, **J2** | Ribbons to the power board and the vent adapter. Leave them as they are. |

## 2. Wire the XIAO

| XIAO | Screen board | Signal |
|---|---|---|
| D0 (GPIO0) | P1 CK | SWD clock |
| D1 (GPIO1) | P1 IO | SWD data |
| D6 (GPIO16) | J3 RX | UART to the dryer |
| D7 (GPIO17) | J3 TX | UART from the dryer |
| GND | J3 GND | ground |
| 3V3 | J3 3V3 | power from the dryer |

- **Mount the XIAO outside the case if you can.** Drill a small hole (with a
  grommet or a printed cover) and fix the XIAO to the outside.
  - **Why:** inside the case its chip reached 63–66 °C during runs at a
    50 °C chamber temperature. Long runs at 75 °C will heat the inside more.
    The ESP32-C6 is specified for ambient temperatures up to 85 °C, so there
    is little margin.
  - **The cost:** longer wires to P1 and J3. Keep that run as short as you
    can (ideally under 15–20 cm), keep the SWD pair together with a ground
    wire alongside, and keep it away from the mains wiring.
- **Keep the SWD wires short.** The C6 drives them at its weakest strength
  to limit ringing.
- **Optional, untested improvements:** a 33–100 Ω resistor in series with CK
  at the XIAO, and a bulk capacitor (e.g. 100 µF) across the XIAO's 3V3 and
  GND.
- **Don't plug the XIAO into USB while it is wired to J3 3V3.** Its regulator
  would then drive the dryer's 3.3 V rail too. Do the first flash (next
  step) before wiring 3V3, or disconnect that wire.

## 3. Flash the XIAO (once, over USB)

```bash
cd esphome
cp secrets.yaml.example secrets.yaml
# edit secrets.yaml: Wi-Fi, an API key, a fallback-hotspot password, a web login
esphome run sh03-dryer-xiao-c6.yaml        # choose the USB port
```

After this, every update goes over Wi-Fi:
`esphome run sh03-dryer-xiao-c6.yaml --device <ip>`.

- **If it can't reach your Wi-Fi,** it raises the "SH03 Dryer Fallback
  Hotspot" network.

Close the case, plug the dryer in and switch it on. The XIAO is powered by
the dryer from now on.

## 4. Check the SWD link

In the ESPHome web page (`http://<ip>/`, with your web login) or in Home
Assistant, press **Check dryer firmware**. The log should show:

```
IDCODE 2ba01477  CPUID 410fc241  ...  flash 256 KiB
Dryer MCU: SWD OK: Cortex-M4, 256 KiB flash
```

If not, see [Troubleshooting](#troubleshooting).

## 5. Back up the original firmware

```bash
tools/backup_dryer.sh <ip>
```

- **What it does:** reads the dryer's whole flash twice (about 4 minutes
  each), checks that both reads match, and saves
  `dumps/sh03_backup_<date>.bin`.
- **Keep that file safe.** It is your way back to the original firmware. `dumps/` is
  git-ignored, and the file contains the manufacturer's firmware, so don't
  share it.
- **Flashing needs it:** the C6 refuses to flash until two identical backups
  have been taken since it booted.

## 6. Install this project's firmware

```bash
make -C firmware clean
make -C firmware CONFIG_HEATERS=1
tools/flash_dryer.sh firmware/build/sh03.bin <ip>
```

The script presses **Arm firmware flash** for you, uploads the image and
follows the progress. The C6:

1. halts the dryer's MCU with the heater pins forced low;
2. writes and verifies every page;
3. resets it.

This takes about a minute. The screen then shows both chambers with a
profile name in each.

Home Assistant then shows the chamber states, profiles, Dry / Keep Dry / Stop buttons and
the profile editor.

## 7. First run: stay with it

Start a short PLA run and watch it. From the panel, select the chamber with
½ and press ▶. In Home Assistant, press Ch1 Dry. What to expect:

| Stage | What you see |
|---|---|
| Start | Heater Power around 70 %, chamber temperature rising |
| Target reached | Power drops, the vents click open (two clicks) |
| Holding | Steady at the target, around 10–20 % power |

Stop it with ▶ or Stop. The [user guide](USER-GUIDE.md) explains the panel,
profiles, keep-dry and the fault codes.

## Going back to the original firmware

```bash
tools/flash_dryer.sh dumps/sh03_backup_<date>.bin <ip>
```

The script leaves out the blank end of the image and writes the rest. The
XIAO config is for this project's firmware: with the original firmware
back, its dryer entities stay empty, but backups and flashing still work.

## Updating

| What | How |
|---|---|
| The XIAO | `esphome run sh03-dryer-xiao-c6.yaml --device <ip>` |
| The dryer firmware | Rebuild, then `tools/flash_dryer.sh firmware/build/sh03.bin <ip>`. After the XIAO has rebooted, take two backups first: `tools/backup_dryer.sh <ip>` (flashing needs them, as above). |

Profiles survive firmware updates: they live in the last flash page, which
the image doesn't touch.

## Troubleshooting

| Symptom | What to check |
|---|---|
| "no SWD response" | Wiring of P1 CK/IO and ground; wire length. The XIAO tries both pin orders when probing. |
| Two backups differ | Run the backup again. Each block is read twice, so a mismatch is rare; if it keeps happening, check the SWD wiring. |
| Flash failed | The dryer's MCU stays halted with the heaters off. Retry the flash, or unplug the dryer and plug it back in, which restarts whatever is in flash. |
| "refused: download /sh03/dump.bin twice" | The XIAO rebooted since the last backups: take two more. |
| No Wi-Fi after a config change | Connect to the fallback hotspot and check `secrets.yaml`. |
| A panel key does nothing | The `tel` line's `tedge` counter shows whether the touch controller signals at all. |

## Notice

This is unofficial firmware for a mains-powered heating appliance. It is
provided as-is, without warranty, and anything you do with it is at your own
risk. The SH03's own hardware protection (if any) is unchanged, but has not
been checked.
