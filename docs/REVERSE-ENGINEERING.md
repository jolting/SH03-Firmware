# How the hardware was worked out

The SH03 has no public schematic. This page explains how each fact in
[HARDWARE-MAP.md](HARDWARE-MAP.md), [WIRING.md](WIRING.md),
[LCD-MAP.md](LCD-MAP.md) and [VENTS.md](VENTS.md) was established, so it can be
checked or extended. All of it was done through the XIAO's SWD link, with
the dryer's case closed.

## Starting point

speed007's [sovol-sh03-dryer](https://github.com/speed007/sovol-sh03-dryer)
supplied the starting facts:

- **Photos and net names:** teardown photos and the screen board's
  silkscreen net names (J1, J2, J3, P1).
- **The touch controller:** that it is an XW05A at I²C address 0x41.

## 1. Reading the running original firmware (read-only)

With the original firmware running, the XIAO read the MCU's peripheral registers over SWD
without halting or writing anything:

| Registers | What they gave |
|---|---|
| GPIO CTL/OCTL | Each pin's mode and level |
| AFIO | Pin remaps, EXTI sources |
| RCU | Which peripheral clocks are on |
| Timers | Prescaler, period and duty (heaters 25 Hz, fans 1 kHz) |
| ADC, DMA | Which channels are sampled and where the results go |

This gave a first pin map ("PB6/PB7 are timer outputs at 25 Hz, so likely
the heaters").

## 2. Static analysis of a backup

A full backup of the original flash (`tools/backup_dryer.sh`, never published)
was disassembled with [Capstone](https://www.capstone-engine.org/). Useful
techniques:

- **Peripheral addresses.** Code that touches a peripheral loads its base
  address, e.g. `0x40010C00` for GPIOB. The places where these appear, both
  as instruction immediates and in literal pools, point to the drivers.
- **Pin tables.** The firmware keeps `{clock, port, pin}` records in flash and in
  initialised RAM. Finding the port addresses in data gave whole tables
  at once: the 8 LCD lines, the 8 vent lines and the I²C buses.
- **Cross-references.** From a table, find the functions that read it, then
  their callers. That separates "set a segment" from "draw a digit" from
  "draw the humidity field".
- **Interpreting values.** Divisions by 3600 and 60 marked the time field.
  Commands sent to the TM1621 matched its datasheet (BIAS 1/3, LCD ON, …).
  A 65 ms pulse followed by a hall reading marked the vents.
- **Strings and the manual.** Error and task names in the firmware, and the
  SH03 manual (moisture vents, fault codes), named what the code does.

Each of these produced a working hypothesis to test, not a final answer.
Only the resulting hardware facts are used here: no code or data tables from
the original firmware are in this project.

## 3. Testing with this project's firmware

The final confirmations came from this project's firmware: drive one thing
at a time and watch everything else.

| Question | Test |
|---|---|
| Which heater heats which chamber? | 15 % for 60 s on one pin; watch both heater NTCs and both air sensors |
| Which fan belongs to which chamber? | After heating both, run one fan alone; see which heater NTC cools |
| Is the fan tach real? | Sweep each fan 100 / 60 / 30 / 0 % and compare the readings |
| Which hall sensor belongs to which vent? | Pulse one vent open; exactly one hall reading jumps |
| Bottom or back vent? | A person watching the dryer names the vent that moved |
| What does each LCD segment show? | Light one icon at a time and photograph the screen |
| What does the touch controller send? | Count interrupt edges and log the codes while keys are pressed |

A USB camera pointed at the screen made the LCD mapping practical. The
photos were taken automatically in sequence with OpenCV.

## Safety while exploring

- **Read-only by default.** Writes to the dryer were limited to full
  flashes, behind two matching backups.
- **Heaters forced off when halting.** When the MCU is halted for flashing,
  the updater makes the heater pins plain outputs driven low first. A halted
  core would otherwise leave a heater PWM timer running.
- **Heater tests:**
  - only with someone at the dryer;
  - short (≤ 60 s) and at low power first;
  - with the interlocks of the moment active.

## What is still open

See the open questions at the end of [HARDWARE-MAP.md](HARDWARE-MAP.md):
intake vs exhaust vent, the vent driver, fan 3, the thermal fuse, and
heater NTC calibration.
