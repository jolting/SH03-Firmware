# Architecture

How the pieces fit together: what runs where, how they talk, and where the
safety-relevant decisions are made.

## The two processors

```mermaid
flowchart LR
    HA[Home Assistant] <-- "ESPHome API (Wi-Fi)" --> C6
    subgraph C6 [XIAO ESP32C6: ESPHome]
        PKG["packages/sh03fw.yaml<br/>parses status lines, sends commands"]
        SWD["sh03_swd component<br/>SWD backup / flash / reset"]
    end
    subgraph GD [GD32F303RC: this firmware]
        FW["drying controller, interlocks,<br/>panel UI, sensors, vents"]
    end
    PKG <-- "J3 UART, text lines" --> FW
    SWD -- "P1 SWD" --> GD
```

The work is split deliberately:

- **The GD32 does all the drying.** That covers heater control, the
  interlocks, the vents, the timer, the profiles and the panel. It works
  with no Wi-Fi and no C6.
- **The C6 is the link to the outside.** It turns the GD32's status lines
  into Home Assistant entities, sends commands, and can back up and
  reprogram the GD32 over SWD. It never drives a heater itself.

Their link is a text protocol on J3 (115200 baud): one status line per
chamber per second, plus commands. It is documented in
[firmware/README.md](../firmware/README.md#protocol-j3-115200-8n1-ascii-lines).
A plain text protocol can be watched and typed by hand, which made bring-up
and debugging much easier.

## GD32 firmware

Bare-metal C with no RTOS. A 1 ms SysTick drives a list of tasks; each task
runs to completion and returns. The main loop runs due tasks, then the
"service" functions that must run on every pass, then feeds the watchdog.

| Task | Period | Job |
|---|---|---|
| `proto_poll` | 5 ms | read and execute command lines |
| `proto_touch` | 10 ms | touch keys → UI |
| `heater_safety_task` | 100 ms | interlocks, heater NTC throttling |
| `vent_task` | 100 ms | move vents towards their requested position, check the halls |
| `ui_task` | 250 ms | redraw the screen, beeps on run events |
| `proto_telemetry` | 1 s | read the GXHT30s, send `tel` / `chs` lines |
| `dryer_task` | 1 s | per-chamber state machine and PI control |
| `tach_task` | 1 s | fan tach rates |

On every pass of the main loop:

- **`heater_service`** drives the heater pins from the current, checked duty
  (1 s time-proportioning window).
- **`vent_service`** ends vent pulses and holds the other vent lines low.
- **`buzzer_service`** times the beeps.

### Layers

```mermaid
flowchart TB
    UI["ui.c: panel keys and screen"] --> DRY
    PROTO["proto.c: J3 commands"] --> DRY
    DRY["dryer.c: states, PI, vent humidity control, keep-dry"] --> HEAT
    DRY --> VENT["vent.c: pulses + hall feedback"]
    DRY --> FANS["fans.c"]
    HEAT["heater.c: interlocks + output"] --> PINS[("PB6 / PB7")]
    GUARD["heater_guard.c: force off"] --> PINS
    START["startup.c: reset and fault handlers"] --> GUARD
```

- **`dryer.c` asks for a duty; `heater.c` decides.** The interlocks live
  below the controller, so a bug in the controller or the UI can at worst
  ask for heat. It can't bypass the checks: fan running at 100 % with its
  tach turning, heater NTC valid and below its limit, chamber air valid and
  below 90 °C.
- **Reset and faults turn the heaters off.** `heaters_force_off()` runs as
  the very first thing after reset, and in every fault or unused interrupt
  handler.
- **A stuck loop also turns them off.** The independent watchdog (~1 s)
  resets the MCU if the main loop stops, which brings us back to the reset
  case.
- **The `CONFIG_HEATERS=0` build can't heat at all.** It leaves the heater
  module, the controller and the UI out entirely.

### State per chamber

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> HEAT: dry / keepdry
    HEAT --> DRY: within 1 °C of target
    HEAT --> COOL: time up / stop
    DRY --> COOL: time up / stop
    COOL --> IDLE: 2 min
    COOL --> KDWAIT: keep-dry
    KDWAIT --> HEAT: humidity above target
    HEAT --> FAULT
    DRY --> FAULT
    FAULT --> COOL: stop
```

### Storage

- **Profiles** live in the last 2 KiB flash page (0x0803F800), with a
  checksum. The firmware image never reaches that page, so profiles survive
  updates.
- **Nothing else is stored.** A run does not resume after a power cut.

## C6 side (ESPHome)

### Config layout

| File | Contents |
|---|---|
| `esphome/sh03-dryer-xiao-c6.yaml` | Base: Wi-Fi, API, web server, the `sh03_swd` component, its buttons, the chip temperature sensor. |
| `packages/sh03fw.yaml` | For this firmware: the UART line parser, entities, buttons, the profile editor, API actions. |
| `packages/room.yaml` | Optional: sends a Home Assistant room sensor to the dryer as the vent reference. |

### `sh03_swd` component

A bit-banged SWD host on GPIO0/GPIO1:

- **The link:** the weakest pin drive strength, line resets and retries, and
  every block read twice and compared.
- **Backup:** `GET /sh03/dump.bin` streams a full read of the 256 KiB flash.
- **Flashing:** `POST /sh03/flash` accepts an image (up to 128 KiB).
  - **Locked by default:** the flash must be armed first, and two identical
    backups must exist since boot.
  - **Writing:** the GD32 is halted and its heater pins forced low. Then
    only pages that differ are rewritten, every page is verified, and the
    GD32 is reset. A failure leaves it halted, with heaters off.
- **Worker task:** the long SWD jobs (backup, flash) run in their own
  FreeRTOS task. The web handlers only collect the upload or stream the
  data. ESPHome's web server expects handlers to return quickly; running
  minutes of SWD work inside one starved the main loop and crashed the web
  server.
