// I2C1 master (STM32F1-style v1 peripheral). Every wait has a timeout; on
// any error the bus is stopped and the peripheral reset.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "i2c.h"
#include "board.h"
#include "clock.h"
#include "hal.h"
#include "sched.h"

#define I2C I2C_SENS
#define TIMEOUT_MS 5u

static bool wait_flag(uint32_t flag)
{
    uint32_t t0 = millis();
    while (!(I2C_STAT0(I2C) & flag)) {
        if (I2C_STAT0(I2C) & (I2C_STAT0_AERR | I2C_STAT0_BERR | I2C_STAT0_LOSTARB))
            return false;
        if (millis() - t0 > TIMEOUT_MS)
            return false;
    }
    return true;
}

static void bus_setup(void)
{
    unsigned mhz = clock_apb1_hz / 1000000u;
    I2C_CTL0(I2C) = 0;
    I2C_CTL1(I2C) = mhz;                          // FREQ
    I2C_CKCFG(I2C) = clock_apb1_hz / (2u * 100000u);  // 100 kHz standard mode
    I2C_RT(I2C) = mhz + 1u;
    I2C_CTL0(I2C) = I2C_CTL0_I2CEN;
}

static bool fail(void)
{
    I2C_CTL0(I2C) |= I2C_CTL0_STOP;
    I2C_CTL0(I2C) |= I2C_CTL0_SRESET;
    I2C_CTL0(I2C) &= ~I2C_CTL0_SRESET;
    bus_setup();
    return false;
}

void i2c_init(void)
{
    RCU_APB2EN |= RCU_APB2_PB;
    RCU_APB1EN |= RCU_APB1_I2C1;
    gpio_mode(GPIOB_BASE, 10, GPIO_AF_OD);
    gpio_mode(GPIOB_BASE, 11, GPIO_AF_OD);
    bus_setup();
}

static bool start(uint8_t addr8)
{
    I2C_STAT0(I2C) = 0;  // clear error flags
    I2C_CTL0(I2C) |= I2C_CTL0_START;
    if (!wait_flag(I2C_STAT0_SBSEND))
        return false;
    I2C_DATA(I2C) = addr8;
    if (!wait_flag(I2C_STAT0_ADDSEND))
        return false;
    (void) I2C_STAT1(I2C);  // clears ADDSEND
    return true;
}

bool i2c_write(uint8_t addr7, const uint8_t *buf, size_t n)
{
    if (!start((uint8_t) (addr7 << 1)))
        return fail();
    while (n--) {
        if (!wait_flag(I2C_STAT0_TBE))
            return fail();
        I2C_DATA(I2C) = *buf++;
    }
    if (!wait_flag(I2C_STAT0_BTC))
        return fail();
    I2C_CTL0(I2C) |= I2C_CTL0_STOP;
    return true;
}

bool i2c_read(uint8_t addr7, uint8_t *buf, size_t n)
{
    if (n == 0)
        return true;
    I2C_CTL0(I2C) |= I2C_CTL0_ACKEN;
    if (!start((uint8_t) ((addr7 << 1) | 1u)))
        return fail();
    while (n) {
        if (n == 1) {
            I2C_CTL0(I2C) &= ~I2C_CTL0_ACKEN;  // NACK the last byte
            I2C_CTL0(I2C) |= I2C_CTL0_STOP;
        }
        if (!wait_flag(I2C_STAT0_RBNE))
            return fail();
        *buf++ = (uint8_t) I2C_DATA(I2C);
        n--;
    }
    return true;
}
