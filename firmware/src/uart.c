// UART3 on PC10 (TX) / PC11 (RX).
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.
#include "uart.h"
#include "board.h"
#include "clock.h"
#include "hal.h"

static volatile char rx_buf[256];
static volatile uint8_t rx_head, rx_tail;

void UART3_IRQHandler(void)
{
    uint32_t st = USART_STAT0(LINK_UART);
    if (st & (USART_STAT_RBNE | USART_STAT_ORERR)) {
        char c = (char) USART_DATA(LINK_UART);  // reading DATA clears both
        uint8_t next = (uint8_t) (rx_head + 1);
        if (next != rx_tail) {
            rx_buf[rx_head] = c;
            rx_head = next;
        }
    }
}

void uart_init(unsigned baud)
{
    RCU_APB2EN |= RCU_APB2_PC;
    RCU_APB1EN |= RCU_APB1_UART3;
    gpio_mode(GPIOC_BASE, 10, GPIO_AF_PP);
    gpio_mode(GPIOC_BASE, 11, GPIO_IN_FLOAT);
    USART_BAUD(LINK_UART) = (clock_apb1_hz + baud / 2) / baud;  // 16x oversampling, 4-bit fraction
    USART_CTL0(LINK_UART) = USART_CTL0_UEN | USART_CTL0_TEN | USART_CTL0_REN | USART_CTL0_RBNEIE;
    irq_enable(IRQ_UART3);
}

bool uart_getc(char *c)
{
    if (rx_tail == rx_head)
        return false;
    *c = rx_buf[rx_tail];
    rx_tail = (uint8_t) (rx_tail + 1);
    return true;
}

void uart_write(const char *s, size_t n)
{
    while (n--) {
        while (!(USART_STAT0(LINK_UART) & USART_STAT_TBE))
            ;
        USART_DATA(LINK_UART) = (uint8_t) *s++;
    }
}

void uart_puts(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    uart_write(s, n);
}
