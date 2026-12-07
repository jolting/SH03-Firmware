# Moisture vents

How the SH03's moisture vents are built and how this project's firmware
controls them. Pins and wiring are also in
[WIRING.md](WIRING.md); the raw findings are in
[HARDWARE-MAP.md](HARDWARE-MAP.md).

## Hardware

Each chamber has two vents: a **bottom vent** and a **back vent**. The SH03
manual calls them the intake and exhaust vents of the "automatic
dehumidifying module". Which of the two is the intake has not been checked
yet. The adapter board labels the four units ACTIVE_DEHUM_A–D.

Each vent is a **latching actuator**:

- **Moving it:** a short pulse on one of its two drive lines moves it open or
  closed.
- **Holding position:** it stays where it is without power. Cutting power to
  the dryer leaves the vents in whatever position they were in.
- **Position sensing:** it has its own analog **hall sensor**. The reading
  jumps by about 900–1100 ADC counts between closed and open.

| Chamber | Vent | Close line | Open line | Hall sensor | Hall closed | Hall open |
|---|---|---|---|---|---|---|
| 1 | bottom | PB8 | PB9 | PC3 (ADC2 IN13) | ~1770 | ~2640 |
| 1 | back | PA11 | PA12 | PC2 (ADC2 IN12) | ~1530 | ~2655 |
| 2 | bottom | PB13 | PB14 | PC0 (ADC2 IN10) | ~1520 | ~2515 |
| 2 | back | PB15 | PC9 | PC1 (ADC2 IN11) | ~1700 | ~2670 |

Measured 2026-12-07 by opening one vent at a time while watching the dryer.
A hall reading above **2100** means open.

The GD32 drives the lines at logic level. Whatever switches the actuator
current (most likely a small H-bridge) is on the adapter board's underside
or inside each vent unit, and hasn't been identified.

### Driving rules

Our firmware follows these rules:

- **Pulse:** one line high for **65 ms**, then low.
- **Lines:** never both lines of a vent high at once. Both low means no
  drive.
- **One at a time:** pulse one vent at a time. Ours also waits at least
  500 ms between pulses.
- **Check the result:** after a pulse, read the hall sensor to confirm the
  vent moved. Ours waits 1 s, then retries up to 3 times before flagging a
  vent fault. A vent fault doesn't stop drying.

## What the manual says

The SH03 manual: the vents open when a chamber reaches its target
temperature and close when drying ends, so the box is sealed. Switching off
at the power switch mid-run leaves them as they are (they latch).

## This project's firmware

### Through a run

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> HeatUp: dry / keepdry (humid)
    HeatUp --> Drying: air within 1 °C of target
    Drying --> CoolDown: time up / stop
    HeatUp --> CoolDown: stop
    CoolDown --> Idle: after 2 min
    CoolDown --> KeepDryWait: keep-dry mode
    KeepDryWait --> HeatUp: humidity above target
    HeatUp --> Fault: interlock
    Drying --> Fault: interlock
```

| State | Vents |
|---|---|
| Idle, heat-up, cool-down, keep-dry waiting, fault | closed |
| Drying | humidity control, below |

At boot our firmware closes any open vent (hall feedback), so the box starts
sealed.

### Humidity control while drying

Relative humidity isn't a usable measure here. Air at 50 °C and 20 %RH holds
more than twice the water of room air at 25 °C and 33 %RH. So the firmware
works with **absolute humidity**: grams of water per m³ of air, computed from
the chamber's GXHT30 temperature and RH using the Magnus formula. It is
within about 1 % of the exact formula from 0 to 100 °C.

The decision compares the chamber's water content with a **reference**:

- **Default (no extra sensor):** the level the chamber flushed down to the
  last time the vents were open. While the vents are open, the chamber air
  is swapped for outside air, so the level it settles at approximates the
  outside water content. The firmware learns it this way, with no room
  sensor.
- **Optional room reading:** if Home Assistant sends a room temperature and
  humidity, and it is less than 10 minutes old, the room's absolute humidity
  is the reference instead.

Rules, once the chamber has reached its target:

1. **First purge.** The vents open immediately, to flush the
   moist air from heat-up.
2. **Closing.** Open vents close when either:
   - the water content has stopped falling (less than 0.15 g/m³ in the last
     minute), or
   - with a room reading, it is within 0.75 g/m³ of the room level.

   On closing, the current level becomes the learned reference.
3. **Reopening.** Closed vents reopen when the water content rises more than
   **1.5 g/m³** above the reference: the filament has given off moisture
   that is worth exhausting.

Timing limits prevent rapid cycling:

| Limit | Value |
|---|---|
| Minimum open | 90 s |
| Maximum open | 10 min |
| Minimum closed | 2 min |

```mermaid
flowchart LR
    O[Vents open] -->|"≥ 90 s and water content<br/>flat or at room level<br/>(or 10 min)"| C[Vents closed<br/>reference = current level]
    C -->|"≥ 2 min and water content<br/>> reference + 1.5 g/m³"| O
```

Why bother: with the vents open the whole time, the heater
keeps reheating fresh room air. Keeping them closed except when the chamber
actually holds excess water saves heat, and exhausts moisture when it is
there to remove.

The constants live at the top of [dryer.c](../firmware/src/dryer.c)
(`VENT_*`). They are starting values and will be tuned from real runs.

## Commands and Home Assistant

### On the J3 line

| Command | Effect |
|---|---|
| `vent <chamber 1-2> <vent 1-2> <open\|close>` | One manual pulse (diagnostics; vent 1 = bottom, 2 = back) |
| `room <0.01 °C> <0.01 %RH>` | Optional room reading, e.g. `room 2350 4120` |

The `chs` status line reports each chamber's vents, water content and
reference:

- `vents=oo` / `cc` (`!` after it marks a vent fault)
- `ah=` the chamber's absolute humidity, g/m³
- `ref=` the reference, g/m³
- `refsrc=chamber|room` where the reference came from

### Home Assistant (ESPHome)

| Entity | What it shows |
|---|---|
| Ch1/Ch2 Vents Open | the hall sensors' view |
| Ch1/Ch2 Absolute Humidity | g/m³ |
| Ch1/Ch2 Vent Reference | g/m³ (diagnostic) |

The room input is optional, and there are two ways to send it:

- the `sh03_room` action, from any automation;
- the [room package](../esphome/packages/room.yaml), which sends a chosen
  Home Assistant temperature and humidity sensor every minute.

The dryer works the same without it.

## Open questions

- **Intake vs exhaust:** which vent is which. Feeling the airflow at each
  with the fan running would settle it.
- **J2 letters:** which ACTIVE_DEHUM letter (A–D) belongs to which vent.
- **The driver:** what switches the actuator current.
- **Tuning:** the margins and times above, from logged runs, including how
  much the open/close cycling actually saves compared with always-open.
