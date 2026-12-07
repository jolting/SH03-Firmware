# SH03 wiring

How the SH03's boards connect, which GD32 pin drives each signal, and how
the XIAO ESP32C6 companion is wired in.

The pin assignments come from analysing the original firmware, live register
reads and tests with this project's firmware (see
[HARDWARE-MAP.md](HARDWARE-MAP.md)). Connector pin
orders come from the screen board's silkscreen. For teardown photos and how
to open the case, see speed007's
[WIRING.md](https://github.com/speed007/sovol-sh03-dryer/blob/main/docs/WIRING.md).

Confidence markers: **(?)** = not yet confirmed.

## Overview

```mermaid
flowchart LR
    XIAO["XIAO ESP32C6<br/>D0 → PA14 SWCLK (P1)<br/>D1 ↔ PA13 SWDIO (P1)<br/>D6 → PC11 RX (J3)<br/>D7 ← PC10 TX (J3)<br/>3V3, GND ← J3"]

    subgraph SCR [Screen board SJ_GZH_PM_V1.2]
        MCU["GD32F303RC"]
        ONB["LCD TM1621 ×2<br/>chip 0: PB0 CS, PC4 WR, PC5 RD, PA7 DATA<br/>chip 1: PB5 CS, PB3 WR, PB4 RD, PD2 DATA<br/>Backlight PB1 · Buzzer PB12<br/>Touch XW05A: I²C1 @0x41, INT PA3"]
        MCU --- ONB
    end

    XIAO <-- "P1 + J3" --> MCU

    MAINS([Mains]) --> PWR["Power board<br/>PSU, heater switching"]
    MCU -- "J1" --> PWR
    PWR --> HEAT

    subgraph HEAT [Heating, fans and sensors]
        direction TB
        subgraph HC1 [Chamber 1]
            H1["Heater PB7"]
            T1["Heater NTC TH1 · PA4"]
            F1["Fan PWM PC6 · tach PA8"]
            S1["Air GXHT30 @0x44"]
        end
        subgraph HC2 [Chamber 2]
            H2["Heater PB6"]
            T2["Heater NTC TH2 · PA5"]
            F2["Fan PWM PC7 · tach PA9"]
            S2["Air GXHT30 @0x45"]
        end
    end

    MCU -- "J2" --> ZJ["Adapter board<br/>SJ_GZH_ZJ_V1.0"]
    ZJ --> VENTS

    subgraph VENTS [Moisture vents]
        direction TB
        subgraph VC1 [Chamber 1]
            V11["Bottom vent<br/>close PB8 · open PB9 · hall PC3"]
            V12["Back vent<br/>close PA11 · open PA12 · hall PC2"]
        end
        subgraph VC2 [Chamber 2]
            V21["Bottom vent<br/>close PB13 · open PB14 · hall PC0"]
            V22["Back vent<br/>close PB15 · open PC9 · hall PC1"]
        end
    end
```

Both air sensors share I²C1 (PB10 SCL, PB11 SDA) with the touch controller.


| Item | Chamber 1 | Chamber 2 | How we know |
|---|---|---|---|
| Heater enable (active high) | PB7 | PB6 | measured: heating each pin alone |
| Heater NTC | TH1, PA4 (ADC0 IN4) | TH2, PA5 (ADC0 IN5) | measured |
| Fan PWM (TIMER7, 1 kHz) | PC6 | PC7 | measured: cooling with one fan |
| Fan tach | PA8 | PA9 | measured: 170 edges/s at 100 % |
| Air temp/RH (GXHT30, I²C1 PB10/PB11) | 0x44 | 0x45 | readings matched the original screen |
| Vent 1 (bottom vent) actuator: close / open | PB8 / PB9 | PB13 / PB14 | measured: vent moved, hall jumped |
| Vent 2 (back vent) actuator: close / open | PA11 / PA12 | PB15 / PC9 | measured: vent moved, hall jumped |
| Vent hall sensors: vent 1 / vent 2 | PC3 / PC2 | PC0 / PC1 | measured: one reading jumps when its vent opens |
| Which vent is intake, which exhaust (bottom vs back) | **(?)** | **(?)** | airflow not yet observed |

The hall sensors are powered from J2's 3V3.

- **Mains stays on the power board.** J1, J2, J3 and P1 on the screen board
  carry low-voltage logic and power only.
- **The heaters are switched on the power board.** The GD32 drives each
  heater enable as a logic-level signal.
- **The ACTIVE_DEHUM units** are the moisture vents: an intake and an
  exhaust vent per chamber. Each is a latching actuator with its own hall
  position sensor, read as an analog value. They open once a chamber is up
  to temperature and close when drying ends (SH03 manual).
- **Vent drivers:** the screen board sends logic-level lines. The driver
  sits on the adapter's underside or inside each unit **(?)**.

## XIAO ESP32C6 companion

```
 XIAO ESP32C6                     Screen board
 ┌───────────────┐
 │ D0  (GPIO0)   ├──────────────── P1 CK   SWD clock
 │ D1  (GPIO1)   ├──────────────── P1 IO   SWD data
 │ D6  (GPIO16)  ├──────────────── J3 RX   UART to the GD32
 │ D7  (GPIO17)  ├──────────────── J3 TX   UART from the GD32
 │ GND           ├──────────────── J3 GND
 │ 3V3           ├──────────────── J3 3V3  power from the dryer's 3.3 V rail
 └───────────────┘
                                   P1 3V3, P1 GND: not connected
```

| XIAO | Screen board | GD32 | Purpose |
|---|---|---|---|
| D0 / GPIO0 | P1 CK | PA14 SWCLK | SWD clock |
| D1 / GPIO1 | P1 IO | PA13 SWDIO | SWD data |
| D6 / GPIO16 | J3 RX | PC11 UART3 RX | commands to the GD32 |
| D7 / GPIO17 | J3 TX | PC10 UART3 TX | status lines from the GD32 |
| GND | J3 GND | | common ground |
| 3V3 | J3 3V3 | | power from the dryer (the GD32's 3.3 V rail) |

Notes:

- **SWD drive strength.** The C6 drives SWD at its weakest pin strength,
  because stronger drive rings on these wires. Keep the SWD wires short.
- **Occasional bit slips** on the SWD link are handled in software: the
  updater reads every block twice and verifies every page it writes. The
  weakest drive strength is the hardware fix.
- **Optional improvements (not tested):** a 33–100 Ω series resistor on CK
  at the XIAO end, and a bulk capacitor (e.g. 100 µF) across the XIAO's 3V3
  and GND pins to keep Wi-Fi current spikes off the dryer's 3.3 V wiring.
- **Mounting:** outside the case is recommended (see
  [GETTING-STARTED.md](GETTING-STARTED.md#2-wire-the-xiao)). Inside, the
  XIAO's chip reached 63–66 °C during 50 °C runs; outside it stays cooler,
  at the cost of longer wires.
- **Shared 3.3 V rail.** The XIAO runs from the same 3.3 V rail as the
  GD32.
- **USB with dryer power.** Don't plug the XIAO into USB while it is wired
  to J3 3V3: the XIAO's own regulator would then drive the dryer's 3.3 V
  rail too. Unplug the dryer, or disconnect the 3V3 wire, first **(?)**: this
  depends on the XIAO's regulator and the dryer's, neither checked.
- **The U2 pin 9 (PA3) wire is not needed.** The XIAO's D2 is unused.

## Screen board connectors

### J1: power board ribbon

Pins as numbered on the silkscreen, bottom to top:

| Pin | Net | GD32 | Function |
|---|---|---|---|
| 1 | GND | | |
| 2 | 5V | | supply from the power board |
| 3 | MC_HUM_SCL | PB10 (I2C1 SCL) | GXHT30 sensors (0x44 ch1, 0x45 ch2) |
| 4 | MC_HUM_SDA | PB11 (I2C1 SDA) | |
| 5 | MC_K_FAN1 | PC6 (TIMER7 CH0 PWM, 1 kHz) | chamber 1 fan (measured) |
| 6 | MC_K_FAN1_FG | PA8 (tach) | chamber 1 fan tachometer |
| 7 | MC_K_FAN2 | PC7 (TIMER7 CH1 PWM) | chamber 2 fan (measured) |
| 8 | MC_K_FAN2_FG | PA9 (tach) | chamber 2 fan tachometer (paired with PC7) |
| 9 | MC_K_FAN3 | unknown **(?)** | fan 3 |
| 10 | MC_K_FAN3_FG | unknown **(?)** | fan 3 tachometer |
| 11 | MC_HOT1 | PB7 (likely; net name unconfirmed) | chamber 1 heater enable, active high (PB7 heats chamber 1: measured) |
| 12 | MC_HOT2 | PB6 (likely; net name unconfirmed) | chamber 2 heater enable, active high (PB6 heats chamber 2: measured) |
| 13 | TH1 | PA4 (ADC0 IN4) | chamber 1 heater NTC (measured) |
| 14 | TH2 | PA5 (ADC0 IN5) | chamber 2 heater NTC (measured) |

Heaters and thermistors were mapped on 2026-12-07 by heating each pin alone
(15 % for 60 s): PB7 raised TH1 by 7 °C and chamber 1 air by 1.7 °C; PB6
raised TH2 by 8 °C and chamber 2 by 1.6 °C, with no crosstalk. Which pin
carries the MC_HOT1 net is inferred from that, not traced.

Fans were mapped the same day by cooling: after both heaters had warmed
up, PC6 alone at 100 % cooled TH1 (30.6 → 29.5 °C) while TH2 stayed flat,
and PC7 alone cooled TH2 (32.6 → 30.6 °C) while TH1 stayed flat.

| Chamber | Heater | Heater NTC | Fan | Fan tach | Air sensor |
|---|---|---|---|---|---|
| 1 | PB7 | TH1 (PA4) | PC6 | PA8 | GXHT30 0x44 |
| 2 | PB6 | TH2 (PA5) | PC7 | PA9 | GXHT30 0x45 |

### J2: moisture vent ribbon (to the SJ_GZH_ZJ adapter)

Each chamber has two moisture vents, an **intake** and an **exhaust** (SH03
manual), so there are four vent units, A–D. Each unit is a latching actuator
with a hall position sensor, and needs three signals: a hall output and two
drive lines.

| Pin | Net | Function |
|---|---|---|
| 1 | GND | |
| 2 | GND | |
| 3 | 3V3 | hall sensor supply |
| 4 | MC_HALLA | vent A position |
| 5 | MC_XQA1 | vent A, close |
| 6 | MC_XQA2 | vent A, open |
| 7 | MC_HALLB | vent B position |
| 8 | MC_XQB1 | vent B, close |
| 9 | MC_XQB2 | vent B, open |
| 10 | MC_HALLC | vent C position |
| 11 | MC_XQC1 | vent C, close |
| 12 | MC_XQC2 | vent C, open |
| 13 | MC_HALLD | vent D position |
| 14 | MC_XQD1 | vent D, close |
| 15 | MC_XQD2 | vent D, open |

The vent drive lines on the GD32:

| Chamber | Vent | Position | Likely J2 letter **(?)** | Close line | Open line | Hall sensor |
|---|---|---|---|---|---|---|
| 1 | 1 | bottom | A | PB8 | PB9 | PC3 (ADC2 IN13) |
| 1 | 2 | back | B | PA11 | PA12 | PC2 (ADC2 IN12) |
| 2 | 1 | bottom | C | PB13 | PB14 | PC0 (ADC2 IN10) |
| 2 | 2 | back | D | PB15 | PC9 | PC1 (ADC2 IN11) |

Measured on 2026-12-07: opening one vent at a time (one 65 ms pulse), a
person watching the dryer named which vent moved, and exactly one hall
reading jumped:

| Vent | Hall reading, closed | Hall reading, open |
|---|---|---|
| Chamber 1 bottom | ~1770 | ~2640 |
| Chamber 1 back | ~1530 | ~2655 |
| Chamber 2 bottom | ~1520 | ~2515 |
| Chamber 2 back | ~1700 | ~2670 |

Closing returned each reading to its baseline. A threshold around 2100 tells
open from closed.

| Known | Source |
|---|---|
| Two vents per chamber, one intake and one exhaust | SH03 manual |
| Which GD32 pin pair belongs to which vent | measured: pulsing each line, watching the vents and halls |
| Line 2 opens and line 1 closes | measured: hall reading after each pulse |
| A 65 ms high pulse moves a vent; both lines low means no drive and the vent holds its position (it latches) | measured with our firmware |
| The vents open once the chamber reaches target temperature and close when drying ends | SH03 manual |

Not yet known:

- **Intake vs exhaust:** which of the bottom and back vents is the intake
  and which is the exhaust. Feeling the airflow with the fan running would
  settle it.
- **Letters:** which J2 letter belongs to which row. A–D in table order is
  only a guess.

### J3: debug UART

| Pin | Net | GD32 |
|---|---|---|
| 1 | 3V3 | (powers the XIAO) |
| 2 | RX | PC11 (UART3 RX) |
| 3 | TX | PC10 (UART3 TX) |
| 4 | GND | |

115200 8N1. Our firmware speaks a line protocol here, described in
[firmware/README.md](../firmware/README.md).

### P1: SWD

| Pin | Net | GD32 |
|---|---|---|
| 1 | 3V3 | (leave unconnected) |
| 2 | IO | PA13 SWDIO |
| 3 | CK | PA14 SWCLK |
| 4 | GND | |

## On-board signals

| Function | GD32 | Notes |
|---|---|---|
| TM1621 chip 0 (chamber 1): CS / WR / RD / DATA | PB0 / PC4 / PC5 / PA7 | open drain, board pull-ups ([LCD-MAP.md](LCD-MAP.md)) |
| TM1621 chip 1 (chamber 2): CS / WR / RD / DATA | PB5 / PB3 / PB4 / PD2 | PB3/PB4 need SWJ_CFG = SWD only |
| Touch controller XW05A | PB10/PB11 (I²C1, 0x41), INT on PA3 (EXTI3, falling) | |
| Backlight enable | PB1 | push-pull, high = on |
| Buzzer | PB12 | push-pull, active high; Q1 on the board |
| Crystal | 8 MHz HXTAL | PLL ×9 = 72 MHz |
