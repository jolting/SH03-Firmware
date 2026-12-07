# SH03 dryer firmware (GD32F303RC)

Replacement firmware for the SH03's screen-board MCU. It is bare-metal C with
no RTOS, no libc and no vendor HAL. A 1 ms SysTick drives a cooperative,
run-to-completion task loop, the same model as Klipper's MCU code. It builds
with `arm-none-eabi-gcc` to about 16 KiB.

Using the dryer with it: [docs/USER-GUIDE.md](../docs/USER-GUIDE.md). How it
is put together: [docs/ARCHITECTURE.md](../docs/ARCHITECTURE.md).

**Status:** in use since 2026-12-07, with supervised runs so far. See
[Testing so far](#testing-so-far).

## Builds

| Build | What it contains |
|---|---|
| `make CONFIG_HEATERS=1` | The dryer: drying controller, profiles, keep-dry, humidity-controlled vents, panel UI. |
| `make` (`CONFIG_HEATERS=0`) | Sensors, fans, vents (manual), LCD and the protocol only. `heater.c`, `dryer.c`, `profiles.c`, `flash.c` and `ui.c` are not compiled, so no code can turn a heater on. Useful for bring-up on a new board. |

The two builds share the object directory: run `make clean` when switching.
`TOOLCHAIN=` overrides the toolchain directory (default
`~/.local/arm-toolchain/bin/`).

## Flashing (through the ESP32-C6)

```bash
tools/backup_dryer.sh                              # two matching backups first
tools/flash_dryer.sh firmware/build/sh03.bin
tools/flash_dryer.sh dumps/sh03_backup_<date>.bin  # back to a backup
```

The C6 does the rest:

1. Halts the GD32 and forces the heater pins low.
2. Writes only the pages that differ, and verifies every page.
3. Resets the GD32.

Progress shows in the "Dryer Firmware" sensor. See
[docs/GETTING-STARTED.md](../docs/GETTING-STARTED.md) for the whole setup.

## Heater safety design

- **Reset handler first:** it drives both heater pins (PB6/PB7) low before
  anything else. Fault handlers and every unused interrupt do the same, then
  wait for the watchdog.
- **One pin driver:** only `heater.c` drives the pins, on every main-loop
  pass. They go high only while a checked request is active (1 s
  time-proportioning window).
- **Watchdog:** a free-running watchdog (~1 s) resets the MCU if the main
  loop stalls. The reset leaves the heaters off.
- **Interlocks:** per chamber, in `heater.c`, and they act whatever the
  controller asks:

| Check | Limit | Fault |
|---|---|---|
| Heater duty | capped at 70 % | |
| Own fan commanded | 100 % while heating | F2 |
| Own fan's tach | ≥ 100 edges/s once 10 s have passed (the tach is only valid at 100 %) | F2 |
| Heater NTC | throttled from 85 °C; trips at 100 °C | H2 |
| Heater NTC shorted / open | | N1 / N2 |
| Heater NTC above 110 °C, even with the heater off | | H2 |
| Chamber air sensor | lost | S1 |
| Chamber air | above 90 °C | H2 |

The drying controller (`dryer.c`) adds two more:

| Check | Fault |
|---|---|
| Chamber more than 10 °C over target | H2 |
| Still more than 3 °C below target, and warmed less than 1 °C in 10 minutes | H1 |

**On a fault:** the heater stops, the vents close and the fan keeps running,
until `stop` (or ▶ on the panel) clears it.

**The C6 side:** whenever it halts the GD32 for flashing, it makes
PB6/PB7 plain outputs driven low first, so a halted or half-flashed MCU
cannot keep a heater on.

None of this replaces the dryer's own hardware protection. Whether it has a
thermal fuse has not been checked.

## Source layout

| File | Purpose |
|---|---|
| `startup.c` | Vector table, reset handler (heaters off first), fault handlers |
| `heater_guard.c` | `heaters_force_off()`: used at reset, in faults and by `heater.c` |
| `heater.c` | Heater output (1 s window) and the interlocks; heater NTC curve |
| `dryer.c` | Per-chamber drying state machine, PI control, vent humidity control, keep-dry |
| `profiles.c`, `flash.c` | 10 profiles stored in the last flash page (0x0803F800) |
| `ui.c` | Panel keys and screen |
| `touch.c` | XW05A touch keys (EXTI3 + I²C) |
| `lcd.c` | TM1621 driver and panel layout ([docs/LCD-MAP.md](../docs/LCD-MAP.md)) |
| `vent.c` | Moisture vents: pulses, hall feedback, retries ([docs/VENTS.md](../docs/VENTS.md)) |
| `humidity.c` | Absolute humidity from temperature and RH |
| `buzzer.c` | Non-blocking beeps (PB12) |
| `fans.c`, `tach.c` | TIMER7 PWM fans (1 kHz); tach edge counting (PA8/PA9) |
| `gxht30.c`, `i2c.c` | Chamber temperature/humidity sensors on I2C1 |
| `adc.c` | Heater NTCs (ADC0), vent hall sensors (ADC2) |
| `uart.c`, `proto.c` | J3 / UART3 to the C6 and the line protocol |
| `clock.c`, `sched.c`, `watchdog.c` | 72 MHz clock, 1 ms tick and task loop, watchdog |
| `board.c`, `board.h` | Pin map; fixed outputs (backlight on, buzzer and vents off) |

## Protocol (J3, 115200 8N1, ASCII lines)

Chambers are numbered 1 and 2. Profile slots are 0–9 here; the ESPHome side
shows them as 1–10.

### Dryer → C6

| Line | When |
|---|---|
| `hello sh03-fw <ver> heaters=<on\|off>` | At boot |
| `tel ms=… c1t=… c1rh=… c2t=… c2rh=… th1=<raw> th2=<raw> hall=a,b,c,d fan1=% fan2=% tach1=… tach2=… tedge=… tfail=… th1c=… th2c=…` | 1 Hz |
| `chs ch=<1\|2> st=<IDLE\|HEAT\|DRY\|COOL\|KDWAIT\|FAULT> kd=<0\|1> p=<slot> name=… t=<°C> rh=<%> left=<s> duty=<%> vents=<oo\|cc…> ah=<g/m³> ref=<g/m³> refsrc=<chamber\|room> fault=<code text\|->` | 1 Hz, one per chamber |
| `prof <slot> <name> <°C> <minutes> <rh %>` | Reply to `prof list` |
| `key k=<1-5> long=<0\|1> raw=<hex> [pulses=… ms=… gap=…]` | Each panel key press |
| `ok …` / `err …` | Reply to every command |

### C6 → dryer

| Command | Effect |
|---|---|
| `dry <ch> <slot>` | Dry once with a profile |
| `keepdry <ch> <slot> [rh]` | Keep-dry mode; `rh` overrides the profile's humidity target |
| `stop [ch]` | Stop one or both chambers (cool-down first if heating); clears a fault |
| `prof list`, `prof set <slot> <name> <°C> <minutes> <rh>`, `prof save`, `prof defaults` | Profiles. `set` and `defaults` change RAM; `save` writes flash. |
| `room <0.01 °C> <0.01 %RH>` | Optional room reading for the vent control, valid 10 minutes |
| `ping`, `status`, `reset` | |
| `fan <1\|2> <0-100>` | Fan duty (overridden while a chamber runs) |
| `vent <ch> <1\|2> <open\|close>` | One manual pulse on a vent (diagnostics) |
| `lcd auto <0\|1>` | Stop or restart the normal screen; `lcd auto 0` before the `lcd` tests below |
| `lcd all <0\|1>`, `lcd raw <chip> <addr> <0-15>`, `lcd seg <chip> <addr> <bit> <0\|1>` | Raw LCD segment tests |
| `lcd char\|icon <ch> <cell> …`, `lcd text <ch> <str>`, `lcd time <ch> <min>`, `lcd bar <0-4> <0\|1>`, `lcd pair <0\|1>` | Higher-level LCD tests |

## Drying

| State | What happens |
|---|---|
| HEAT | PI control on the chamber air; vents closed; fan at 100 %. Moves to DRY within 1 °C of target. |
| DRY | Holds the target; vents follow the humidity control in [docs/VENTS.md](../docs/VENTS.md). The timer runs from the start of HEAT. |
| COOL | Heater off, vents closed, fan for 2 minutes, then IDLE (or KDWAIT in keep-dry). |
| KDWAIT | Keep-dry: heater, fan and vents off. After 10 minutes of settling, humidity above target starts a cycle of at most 2 h. |
| FAULT | Heater off, vents closed, fan on, until `stop`. |

The PI controller gives 10 % duty per °C of error, plus an integral term of
1.2 % per °C per minute, with anti-windup (constants at the top of
`dryer.c`).

## Panel

Key map, screen and beeps: see the [user guide](../docs/USER-GUIDE.md).

Notes for developers:

- **Touch timing.** The XW05A pulses its interrupt line repeatedly while a
  key is held, and never reports a release. A press therefore ends after
  350 ms without a pulse. A long press is 1.5 s of continuous pulses.
- **Tuning data.** The `key` line's `pulses`/`ms`/`gap` fields are there to
  tune that release gap.

## Testing so far

Every item was done supervised on 2026-12-07:

| Area | Result |
|---|---|
| Sensors and display | All sensors read correctly. The screen was checked segment by segment on camera. |
| Heaters, thermistors and fans | Each pin heated or cooled the chamber it was expected to. Each fan's tach was measured. |
| PLA drying runs (50 °C) | Heat-up from 28 °C in about 2½ minutes; holds ±0.1 °C at about 11 % heater power. Both chambers ran at once. |
| Vents | Opened and closed by hand, then under humidity control. |
| Panel keys | Profile choice, start/stop and selection all work. |

## Known gaps

- **Untested so far:**
  - drying at the higher temperatures (ABS/PA at 75 °C), where the heater
    NTC throttle may limit power;
  - full-length runs;
  - keep-dry over hours;
  - a run with real wet filament.
- **Vent control on an empty chamber:** the water content barely falls with
  the vents open, so the vents cycle every few minutes. See VENTS.md.
- **Heater NTC curve:** a generic 100 kΩ / β 4092 model with a 10 kΩ
  pull-up (`tools/ntc_table.py`), not yet calibrated against a reference
  thermometer.
- **Power loss:** after a power cut or reset, a run does not resume.
- **Unused hardware:** fan 3 (MC_K_FAN3) is not driven.
