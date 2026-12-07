// Minimal GD32F30x register definitions (only what this firmware uses).
// The F30x peripherals are laid out like the STM32F1 family.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#pragma once
#include <stdint.h>

#define REG32(a) (*(volatile uint32_t *) (uintptr_t) (a))

// ---- base addresses
#define FWDGT_BASE  0x40003000u
#define UART3_BASE  0x40004C00u
#define I2C1_BASE   0x40005800u
#define AFIO_BASE   0x40010000u
#define EXTI_BASE   0x40010400u
#define GPIOA_BASE  0x40010800u
#define GPIOB_BASE  0x40010C00u
#define GPIOC_BASE  0x40011000u
#define GPIOD_BASE  0x40011400u
#define ADC0_BASE   0x40012400u
#define TIMER0_BASE 0x40012C00u
#define TIMER7_BASE 0x40013400u
#define ADC2_BASE   0x40013C00u
#define RCU_BASE    0x40021000u
#define FMC_BASE    0x40022000u

// ---- RCU (clocks)
#define RCU_CTL     REG32(RCU_BASE + 0x00)
#define RCU_CFG0    REG32(RCU_BASE + 0x04)
#define RCU_AHBEN   REG32(RCU_BASE + 0x14)
#define RCU_APB2EN  REG32(RCU_BASE + 0x18)
#define RCU_APB1EN  REG32(RCU_BASE + 0x1C)
#define RCU_RSTSCK  REG32(RCU_BASE + 0x24)
#define RCU_CTL_HXTALEN  (1u << 16)
#define RCU_CTL_HXTALSTB (1u << 17)
#define RCU_CTL_PLLEN    (1u << 24)
#define RCU_CTL_PLLSTB   (1u << 25)
#define RCU_APB2_AFIO   (1u << 0)
#define RCU_APB2_PA     (1u << 2)
#define RCU_APB2_PB     (1u << 3)
#define RCU_APB2_PC     (1u << 4)
#define RCU_APB2_PD     (1u << 5)
#define RCU_APB2_ADC0   (1u << 9)
#define RCU_APB2_TIMER0 (1u << 11)
#define RCU_APB2_TIMER7 (1u << 13)
#define RCU_APB2_ADC2   (1u << 15)
#define RCU_APB1_UART3  (1u << 19)
#define RCU_APB1_I2C1   (1u << 22)

#define FMC_WS      REG32(FMC_BASE + 0x00)
#define FMC_KEY0    REG32(FMC_BASE + 0x04)
#define FMC_STAT0   REG32(FMC_BASE + 0x0C)
#define FMC_CTL0    REG32(FMC_BASE + 0x10)
#define FMC_ADDR0   REG32(FMC_BASE + 0x14)
#define FMC_STAT0_BUSY  (1u << 0)
#define FMC_STAT0_PGERR (1u << 2)
#define FMC_STAT0_WPERR (1u << 4)
#define FMC_STAT0_ENDF  (1u << 5)
#define FMC_CTL0_PG     (1u << 0)
#define FMC_CTL0_PER    (1u << 1)
#define FMC_CTL0_START  (1u << 6)
#define FMC_CTL0_LK     (1u << 7)

// ---- GPIO
#define GPIO_CTL0(p)  REG32((p) + 0x00)
#define GPIO_CTL1(p)  REG32((p) + 0x04)
#define GPIO_ISTAT(p) REG32((p) + 0x08)
#define GPIO_OCTL(p)  REG32((p) + 0x0C)
#define GPIO_BOP(p)   REG32((p) + 0x10)
#define GPIO_BC(p)    REG32((p) + 0x14)
// 4-bit pin configurations (CTL[1:0] << 2 | MD[1:0])
#define GPIO_IN_ANALOG  0x0u
#define GPIO_IN_FLOAT   0x4u
#define GPIO_IN_PULL    0x8u   // pull direction from OCTL
#define GPIO_OUT_PP     0x2u   // 2 MHz
#define GPIO_OUT_OD     0x6u
#define GPIO_AF_PP      0x9u   // 10 MHz
#define GPIO_AF_OD      0xDu

#define AFIO_PCF0   REG32(AFIO_BASE + 0x04)
#define AFIO_EXTISS0 REG32(AFIO_BASE + 0x08)
#define AFIO_EXTISS2 REG32(AFIO_BASE + 0x10)

#define EXTI_INTEN  REG32(EXTI_BASE + 0x00)
#define EXTI_FTEN   REG32(EXTI_BASE + 0x0C)
#define EXTI_PD     REG32(EXTI_BASE + 0x14)

// ---- USART / UART (STAT0, DATA, BAUD, CTL0)
#define USART_STAT0(u) REG32((u) + 0x00)
#define USART_DATA(u)  REG32((u) + 0x04)
#define USART_BAUD(u)  REG32((u) + 0x08)
#define USART_CTL0(u)  REG32((u) + 0x0C)
#define USART_STAT_RBNE (1u << 5)
#define USART_STAT_TBE  (1u << 7)
#define USART_STAT_ORERR (1u << 3)
#define USART_CTL0_UEN    (1u << 13)
#define USART_CTL0_RBNEIE (1u << 5)
#define USART_CTL0_TEN    (1u << 3)
#define USART_CTL0_REN    (1u << 2)

// ---- I2C (v1, STM32F1-like)
#define I2C_CTL0(i)  REG32((i) + 0x00)
#define I2C_CTL1(i)  REG32((i) + 0x04)
#define I2C_DATA(i)  REG32((i) + 0x10)
#define I2C_STAT0(i) REG32((i) + 0x14)
#define I2C_STAT1(i) REG32((i) + 0x18)
#define I2C_CKCFG(i) REG32((i) + 0x1C)
#define I2C_RT(i)    REG32((i) + 0x20)
#define I2C_CTL0_I2CEN  (1u << 0)
#define I2C_CTL0_START  (1u << 8)
#define I2C_CTL0_STOP   (1u << 9)
#define I2C_CTL0_ACKEN  (1u << 10)
#define I2C_CTL0_SRESET (1u << 15)
#define I2C_STAT0_SBSEND  (1u << 0)
#define I2C_STAT0_ADDSEND (1u << 1)
#define I2C_STAT0_BTC     (1u << 2)
#define I2C_STAT0_RBNE    (1u << 6)
#define I2C_STAT0_TBE     (1u << 7)
#define I2C_STAT0_BERR    (1u << 8)
#define I2C_STAT0_LOSTARB (1u << 9)
#define I2C_STAT0_AERR    (1u << 10)
#define I2C_STAT1_I2CBSY  (1u << 1)

// ---- ADC
#define ADC_STAT(a)   REG32((a) + 0x00)
#define ADC_CTL0(a)   REG32((a) + 0x04)
#define ADC_CTL1(a)   REG32((a) + 0x08)
#define ADC_SAMPT0(a) REG32((a) + 0x0C)
#define ADC_SAMPT1(a) REG32((a) + 0x10)
#define ADC_RSQ0(a)   REG32((a) + 0x2C)
#define ADC_RSQ2(a)   REG32((a) + 0x34)
#define ADC_RDATA(a)  REG32((a) + 0x4C)
#define ADC_STAT_EOC     (1u << 1)
#define ADC_CTL1_ADCON   (1u << 0)
#define ADC_CTL1_CLB     (1u << 2)
#define ADC_CTL1_RSTCLB  (1u << 3)
#define ADC_CTL1_ETERC   (1u << 20)
#define ADC_CTL1_SWRCST  (1u << 22)

// ---- timers
#define TIMER_CTL0(t)   REG32((t) + 0x00)
#define TIMER_SWEVG(t)  REG32((t) + 0x14)
#define TIMER_CHCTL0(t) REG32((t) + 0x18)
#define TIMER_CHCTL2(t) REG32((t) + 0x20)
#define TIMER_PSC(t)    REG32((t) + 0x28)
#define TIMER_CAR(t)    REG32((t) + 0x2C)
#define TIMER_CH0CV(t)  REG32((t) + 0x34)
#define TIMER_CH1CV(t)  REG32((t) + 0x38)
#define TIMER_CCHP(t)   REG32((t) + 0x44)
#define TIMER_CCHP_POEN (1u << 15)

// ---- free watchdog
#define FWDGT_CTL   REG32(FWDGT_BASE + 0x00)
#define FWDGT_PSC   REG32(FWDGT_BASE + 0x04)
#define FWDGT_RLD   REG32(FWDGT_BASE + 0x08)
#define FWDGT_STAT  REG32(FWDGT_BASE + 0x0C)

// ---- Cortex-M4 core
#define SYST_CSR    REG32(0xE000E010u)
#define SYST_RVR    REG32(0xE000E014u)
#define SYST_CVR    REG32(0xE000E018u)
#define NVIC_ISER(n) REG32(0xE000E100u + 4u * (n))
#define SCB_CPACR   REG32(0xE000ED88u)
#define SCB_AIRCR   REG32(0xE000ED0Cu)

#define IRQ_EXTI3  9
#define IRQ_EXTI5_9 23
#define IRQ_UART3  52

static inline void irq_enable(unsigned n) { NVIC_ISER(n >> 5) = 1u << (n & 31); }
static inline void irq_disable_all(void) { __asm volatile("cpsid i" ::: "memory"); }
static inline void irq_enable_all(void) { __asm volatile("cpsie i" ::: "memory"); }
