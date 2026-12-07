# SH03 screen board: hardware map

How the screen board's GD32 connects to the rest of the dryer. It was worked
out in three ways (see [REVERSE-ENGINEERING.md](REVERSE-ENGINEERING.md)):

- **Live register reads:** the original firmware's peripheral setup read
  over SWD (GPIO/AFIO/RCU/timer/ADC/DMA registers), read-only.
- **Static analysis:** of a backup of the original firmware, for pins and
  timings only.
- **Tests with this project's firmware:** each heater, fan and vent driven on
  its own while the sensors (and a camera on the screen) were watched.

All dates are 2026-12-07.

MCU: **GD32F303RC** (LQFP64, 256 KiB flash). Earlier community notes say "CC", but PA3
is pin 17 and UART3 (PC10/PC11) is in use, both of which only exist on the 64-pin
package.

## Pins

| Function | Pin(s) | Peripheral / config | Confidence |
|---|---|---|---|
| Heaters MC_HOT1/HOT2 | PB7 = chamber 1, PB6 = chamber 2 | active high; ours drives them as GPIO with a 1 s time-proportioning window | confirmed (measured with our firmware) |
| Fans MC_K_FANx (PWM) | PC6 = chamber 1, PC7 = chamber 2 | TIMER7 CH0/CH1 PWM, 1 kHz | confirmed (measured) |
| Fan tach MC_K_FANx_FG | PA8 = chamber 1, PA9 = chamber 2 | EXTI8/9 edge count in ours | confirmed (see Fan tachometers) |
| Heater thermistors TH1/TH2 | PA4 = chamber 1, PA5 = chamber 2 | ADC0 IN4/IN5 | confirmed (measured) |
| Vent hall sensors MC_HALLA-D | ch1 bottom PC3, back PC2; ch2 bottom PC0, back PC1 | ADC2 IN13/IN12/IN10/IN11, analog: closed ~1500–1770, open ~2500–2670 | confirmed (measured) |
| Moisture vents (latching actuators), close / open line | ch1 bottom PB8/PB9, back PA11/PA12; ch2 bottom PB13/PB14, back PB15/PC9 | push-pull pairs at logic level; 65 ms pulse on one line moves a vent, both low = hold | confirmed (measured); details in [VENTS.md](VENTS.md) |
| I²C (GXHT30 ×2, XW05A touch @0x41) | PB10 SCL, PB11 SDA | I2C1 (+DMA0 CH3/CH4) | confirmed |
| Touch INT | PA3 | EXTI3 falling edge | confirmed |
| J3 debug UART | PC10 TX, PC11 RX | UART3 115200 8N1 | confirmed |
| SWD (P1) | PA13, PA14 | SWJ_CFG=2: JTAG off, SW-DP on | confirmed |
| TM1621 ×2 (CS/WR/RD/DATA) | chip 0: PB0/PC4/PC5/PA7, chip 1: PB5/PB3/PB4/PD2 | open-drain GPIO, idle high | confirmed from driver code, see [LCD-MAP.md](LCD-MAP.md) |
| Backlight enable | PB1 | push-pull, high = on | confirmed (the whole panel goes dark when PB1 floats) |
| Buzzer | PB12 | push-pull, active high; TIMER6 + DMA keep writing BOP = PB12 reset (beep auto-off) | confirmed from code |
| Unused / unknown inputs | PA0–PA2, PA10, PA15, PC8, PC12–PC15, PD0, PD1 | inputs | — |

Clocks enabled: AFIO, GPIOA–D, ADC0, ADC2, TIMER0, TIMER3, TIMER5, TIMER6, TIMER7,
UART3, I2C1, DMA0.

## Chamber air sensors (GXHT30)

One digital temperature and humidity sensor per chamber. The GXHT30 is an
SHT30-compatible part (Chinese; maker believed to be GXCAS, unverified). It
gives the screen's "% HU" humidity and "°C CT" chamber temperature.

| | Chamber 1 | Chamber 2 |
|---|---|---|
| I²C address | 0x44 | 0x45 |
| Bus | I2C1: PB10 SCL, PB11 SDA, via J1 MC_HUM_SCL/SDA | same bus |

The same bus also carries the XW05A touch controller at 0x41.

How our firmware reads it ([gxht30.c](../firmware/src/gxht30.c)):

1. Send the single-shot command `0x24 0x00`: high repeatability, no clock
   stretching.
2. Read the result one reporting period (1 s) later. A measurement takes 15 ms or
   less.
3. The result is 6 bytes: temperature MSB, LSB, CRC; then humidity MSB, LSB,
   CRC. CRC-8 uses polynomial 0x31 and init 0xFF.
4. Convert: T = −45 + 175 · raw / 65535 °C; RH = 100 · raw / 65535 %.

Notes:

- These sensors measure the chamber air, not the heater. Each heater block
  has its own NTC (TH1/TH2). In the heater tests the NTC rose 7–8 °C while the
  air rose under 2 °C.
- Accuracy for this part is not checked. SHT30-class sensors are usually
  quoted around ±0.2–0.3 °C and ±2–3 %RH.
- Our readings matched the original firmware's screen (2026-12-07). The two
  chambers typically read a few °C apart.

## Moisture vents

The SH03 manual: the intake and exhaust vents of each chamber's automatic
dehumidifying module open when the chamber reaches its target temperature,
and close automatically when drying ends or is ended with the start/end key,
so the box is sealed. Switching off at the power switch leaves them as they
are (they latch). The hall sensors report each vent's position. Our
firmware's vent control is described in [VENTS.md](VENTS.md).

- Each vent has a close line and an open line. A 65 ms high pulse on one of
  them moves the vent; both low = no drive, and the vent latches.
- After a pulse, the hall sensor shows whether the vent moved.

## Fan tachometers

Measured with our firmware on 2026-12-07 (falling edges per second on
PA8/PA9):

| Duty | Fan 1 | Fan 2 |
|---|---|---|
| 100 % | 170 | 170 |
| 60 % | ~600 | ~600 |
| 30 % | ~540 | ~540 |

At 100 % the reading is clean: it climbs from 0 to 170 over about 9 s and
then holds. With the 1 kHz PWM switching, the tach line picks up the PWM and
reads more than at full speed, whether or not the fan turns. Only trust the
tach at 100 %, or filter it against the PWM.

## Open questions

- Thermal fuse or bimetal cutoff on the heaters: unknown (case closed).
- Fan 3 (MC_K_FAN3 on J1): pin unknown; not driven by ours.
- Which vent of each chamber is the intake and which the exhaust.
- What switches the vent actuators (on the adapter board's underside or in
  the vent units).
- The heater thermistor curve: ours assumes a generic 100 kΩ / β 4092 NTC
  with a 10 kΩ pull-up (`tools/ntc_table.py`). It reads plausibly at room
  temperature but is not calibrated against a reference thermometer.
