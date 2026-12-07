// SH03 dryer firmware (GD32F303RC, bare metal).
//
// Two builds: CONFIG_HEATERS=1 is the dryer (drying controller, profiles,
// panel UI); CONFIG_HEATERS=0 leaves the heaters, the drying controller and
// the UI out entirely (sensors, fans, LCD and the protocol only). In both,
// the heater pins are driven low from the first instruction after reset.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "adc.h"
#include "board.h"
#include "buzzer.h"
#include "clock.h"
#include "gd32f30x.h"
#include "fans.h"
#include "heater_guard.h"
#include "i2c.h"
#include "lcd.h"
#include "tach.h"
#include "vent.h"
#if CONFIG_HEATERS
#include "dryer.h"
#include "heater.h"
#include "profiles.h"
#include "ui.h"
#endif
#include "proto.h"
#include "sched.h"
#include "touch.h"
#include "uart.h"
#include "watchdog.h"

static struct task tasks[] = {
    {"proto", 5, proto_poll, 0},
    {"touch", 10, proto_touch, 0},
    {"telemetry", 1000, proto_telemetry, 0},
    {"tach", 1000, tach_task, 0},
    {"vent", 100, vent_task, 0},
#if CONFIG_HEATERS
    {"heater", 100, heater_safety_task, 0},
    {"dryer", 1000, dryer_task, 0},
    {"ui", 250, ui_task, 0},
#endif
};

int main(void)
{
    heaters_force_off();
    clock_init();
    board_init();
    watchdog_init();
    sched_init();
    uart_init(115200);
    i2c_init();
    adc_init();
    fans_init();
    touch_init();
    lcd_init();
    tach_init();
#if CONFIG_HEATERS
    heater_init();
    profiles_init();
    dryer_init();
    ui_init();
#endif
    irq_enable_all();
    proto_init();

    for (;;) {
        vent_service();
        buzzer_service();
#if CONFIG_HEATERS
        heater_service();  // drives the pins; low unless a checked heat run is active
#else
        heaters_force_off();  // cheap; re-asserts the pins every loop
#endif
        sched_run(tasks, sizeof(tasks) / sizeof(tasks[0]));
        watchdog_feed();
    }
}
