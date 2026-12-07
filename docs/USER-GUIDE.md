# Using the SH03 with this firmware

How to dry filament with the dryer's own panel and from Home Assistant once
this project's firmware is on the dryer. Developer details (protocol,
interlocks, build) are in [firmware/README.md](../firmware/README.md); how the
moisture vents behave is in [VENTS.md](VENTS.md).

## The screen

Each chamber has its own panel:

```
  ① ┌──────────────┐
    │   33 %HU     │  humidity in the chamber
    │   PETG       │  profile name (blinks while the chamber is selected)
    │ 65 °C TT  25 °C CT │  target and current chamber temperature
    │   05:56      │  time left (idle: the profile's drying time)
    └──────────────┘
```

| Item | Meaning |
|---|---|
| Profile name | Idle: the profile that ▶ would start. Running: the profile in use. A blinking code such as `H1` means a fault (see [Faults](#faults)). |
| TT | Target temperature. |
| CT | Current chamber temperature. |
| Time | Time left in the run. Idle: the profile's drying time. |
| Colon in the time | Blinks while the chamber is heating or drying. |
| Heating + fan symbol | The chamber's heater is on. |
| AUTO | Keep-dry mode is on. |

## The keys

| Key | Short press | Hold 1.5 s |
|---|---|---|
| ½ | Select chamber 1 or 2 (the selected chamber's name blinks) | Select both chambers |
| ▲ ▼ | Idle chamber: choose the profile. While editing: change the value. | |
| ▶ | Idle: start drying. Running: stop. | |
| ⚙ | Edit the selected profile: temperature, then time, then done | Keep-dry on/off |

Every key beeps. The selection highlight disappears 10 seconds after the
last key press.

### Dry a spool

1. Press **½** until the chamber you want is selected (its name blinks).
2. Press **▲/▼** to choose the profile (PLA, PETG, ABS, …). Its temperature
   and time show as you scroll.
3. Press **▶**. Two beeps: the chamber starts heating.

What happens next:

- **Heat-up:** the chamber heats with its vents closed until it reaches the
  target.
- **Drying:** the vents open and close as needed (two clicks each time: the
  bottom vent, then the back vent).
- **End:** three beeps when the time is up. The heater stops, the vents
  close, and the fan runs for 2 minutes to cool the heater.

To stop early, select the chamber and press **▶**.

### Change a profile

With the chamber selected and idle:

1. Press **⚙**. The target temperature blinks. Use **▲/▼** (1 °C steps,
   35–80 °C).
2. Press **⚙** again. The time blinks. Use **▲/▼** (30-minute steps).
3. Press **⚙** once more to finish.

The change is saved in the dryer and kept through power cycles. It is also
saved if you stop pressing keys for 10 seconds. The profile names can only
be changed from Home Assistant.

### Keep-dry (storage) mode

Select the chamber and **hold ⚙** for 1.5 s. AUTO appears.

- **Waiting:** the chamber sits with heater, fan and vents off and watches
  its humidity.
- **Drying:** when the humidity rises above the profile's keep-dry target
  (e.g. 15 %), it runs a drying cycle of up to 2 hours, then goes back to
  waiting.
- **Turning it off:** hold ⚙ again. AUTO disappears.

### Both chambers at once

Hold **½** until both names blink. **▲/▼**, **▶** and hold-**⚙** then act on
both chambers. Editing a profile needs a single chamber.

## Home Assistant

The dryer appears as **SH03 Dryer** through ESPHome. Per chamber:

| Entity | What it does |
|---|---|
| Ch1/Ch2 Profile | Profile slot (1–10) for the next start. "Selected Profile" shows its name, temperature, time and keep-dry humidity. |
| Ch1/Ch2 Dry, Keep Dry, Stop | Buttons: start, keep-dry, stop. |
| Ch1/Ch2 State | Idle, Heating up, Drying, Cooling down, Keep-dry (waiting) or Fault. Fault shows the code and reason. |
| Ch1/Ch2 Temperature, Humidity, Target Temperature, Time Remaining | The readings shown on the screen. |
| Ch1/Ch2 Heater Temperature, Heater Power | The heater block's thermistor, and the heater's current power. |
| Ch1/Ch2 Vents Open | Whether the vents are open. |
| Ch1/Ch2 Absolute Humidity | The chamber's water content, g/m³. |

Profiles are edited under **Configuration**:

1. Choose **Profile Edit Slot**. The fields load.
2. Change the name (up to 4 characters), temperature, hours and keep-dry
   humidity.
3. Press **Profile Save**.

**Profile Reset to Defaults** restores the built-in list. The **Profiles**
sensor lists all ten.

Automations can use the `sh03_dry`, `sh03_keepdry`, `sh03_stop`,
`sh03_profile_set` and `sh03_room` actions. Everything also works without
Wi-Fi: the drying runs on the dryer itself.

## Default profiles

| Slot | Profile | °C | Time | Keep-dry |
|---|---|---|---|---|
| 1 | PLA | 50 | 6 h | 15 % |
| 2 | PETG | 65 | 6 h | 15 % |
| 3 | ABS | 75 | 6 h | 15 % |
| 4 | ASA | 75 | 6 h | 15 % |
| 5 | TPU | 55 | 8 h | 15 % |
| 6 | PA | 75 | 12 h | 10 % |
| 7 | PC | 75 | 8 h | 10 % |
| 8 | PVA | 50 | 8 h | 10 % |
| 9 | PP | 55 | 6 h | 15 % |
| 10 | PET | 65 | 6 h | 15 % |

These are common starting points. Check your filament maker's
recommendation.

## Faults

On a fault the heater stops, the vents close, the fan keeps running, the
screen blinks the code, and the dryer beeps three long beeps. Press **▶** on
that chamber, or **Stop** in Home Assistant, to clear it. Then check the
cause before starting again.

| Code | Meaning |
|---|---|
| H1 | Not heating: the chamber warmed less than 1 °C in 10 minutes while well below target |
| H2 | Too hot: chamber more than 10 °C over target, chamber over 90 °C, or the heater thermistor over its limit |
| N1 / N2 | Heater thermistor shorted / open |
| F2 | Fan not at full speed or not turning while heating |
| S1 | Chamber air sensor not answering |

## Notice

This is unofficial firmware for a mains-powered heating appliance. It is
provided as-is, without warranty; use it at your own risk. Its interlocks
are described in [firmware/README.md](../firmware/README.md). They are no
substitute for the dryer's own hardware protection, or for keeping an eye on
it.
