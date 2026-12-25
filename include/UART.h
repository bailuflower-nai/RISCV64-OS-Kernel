#pragma once

#define UART_BASE (0x10000000UL+0xffffffc000000000UL)

#define UART_RBR 0//READ
#define UART_THR 0//WRITE
#define UART_DLL 0
#define UART_IER 1//中断
#define UART_DLM 1
#define UART_IIR 2
#define UART_FCR 2
#define UART_LCR 3//DLAB
#define UART_MCR 4
#define UART_LSR 5//是否有数据，是否发送
#define UART_MSR 6
#define UART_SCR 7

#define LCR_DLAB (1<<7)
#define LCR_8N1 0x03

#define LSR_DR (1<<0)
#define LSR_THRE (1<<5)
#define LSR_TEMT (1<<6)

#define FCR_FIFO_EN (1<<0)
#define FCR_RXCLR (1<<1)
#define FCR_TXCLR (1<<2)

#define UART_CLK 3686400UL
#define UART_BAUD 115200UL
#define UART_DIVISOR (UART_CLK/(16*UART_BAUD))

#define UART_IRQ 10

#define IER_RX (1<<0)
#define IER_TX (1<<1)

#define IIR_RX 0x04
#define IIR_TX 0x02
#define IIR_RXTO 0x0c
#define IIR_LSR 0x06

extern volatile uint64_t rx_overflow;

void uart_init();
int uart_putc(uint8_t c);
long uart_getc();
void uart_flush(void);

void uart_isr(void);

//console端
void putchar(char c);
long getchar();
