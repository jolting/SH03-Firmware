// SH03 screen board (SJ_GZH_PM_V1.2) pin map. Details and how each pin was
// established: docs/HARDWARE-MAP.md and docs/WIRING.md.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include "gd32f30x.h"

#define HXTAL_HZ   8000000u
#define SYSCLK_HZ  72000000u
#define APB1_HZ    36000000u   // UART3, I2C1
#define APB2_HZ    72000000u   // TIMER0/7, ADC

// Heaters: active high. Measured: PB7 heats chamber 1 (thermistor TH1), PB6 chamber 2 (TH2).
#define HEATER_PORT     GPIOB_BASE
#define HEATER_A_PIN    6
#define HEATER_B_PIN    7
#define HEATER_CH1_PIN  HEATER_B_PIN  // PB7
#define HEATER_CH2_PIN  HEATER_A_PIN  // PB6

// Fans: TIMER7 CH0/CH1, 1 kHz PWM. PC6 = chamber 1, PC7 = chamber 2 (measured)
#define FAN_PORT        GPIOC_BASE
#define FAN_A_PIN       6
#define FAN_B_PIN       7
// Fan tachometers: TIMER0 CH0/CH1 capture (PA8/PA9) - not used yet

// Heater thermistors: TH1 (PA4, ADC0 IN4) = chamber 1, TH2 (PA5, IN5) = chamber 2
#define TH_ADC          ADC0_BASE
#define TH_A_CH         4
#define TH_B_CH         5

// Actuator position hall sensors A-D: ADC2 IN10-13 (PC0-PC3)
#define HALL_ADC        ADC2_BASE
#define HALL_FIRST_CH   10

// I2C1: GXHT30 humidity sensors (0x44 ch1, 0x45 ch2) and XW05A touch (0x41)
#define I2C_SENS        I2C1_BASE
#define GXHT30_ADDR_CH1 0x44
#define GXHT30_ADDR_CH2 0x45
#define XW05A_ADDR      0x41

// Touch interrupt: PA3, falling edge (EXTI3)
#define TOUCH_INT_PORT  GPIOA_BASE
#define TOUCH_INT_PIN   3

// J3: UART3 to the ESP32-C6 (PC10 TX, PC11 RX)
#define LINK_UART       UART3_BASE

// TM1621 LCD drivers (open drain, board pull-ups); see docs/LCD-MAP.md. PB3/PB4 need SWJ_CFG = SWD only.
#define LCD0_CS    GPIOB_BASE, 0
#define LCD0_WR    GPIOC_BASE, 4
#define LCD0_RD    GPIOC_BASE, 5
#define LCD0_DATA  GPIOA_BASE, 7
#define LCD1_CS    GPIOB_BASE, 5
#define LCD1_WR    GPIOB_BASE, 3
#define LCD1_RD    GPIOB_BASE, 4
#define LCD1_DATA  GPIOD_BASE, 2
// Latching actuators, 2 per chamber, pin pairs: ch1 PB8/PB9, PA11/PA12;
// ch2 PB13/PB14, PB15/PC9. Positions read by the hall sensors (PC0-PC3).
// Backlight enable: PB1, high = on.
#define BACKLIGHT_PIN 1
// Buzzer: PB12, active high.
#define BUZZER_PIN 12

void board_init(void);  // fixed outputs: backlight on, buzzer and vents off
