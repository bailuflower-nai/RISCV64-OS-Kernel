#include "kernel.h"

#define SET_PRIORITY(irq) (*(volatile uint32_t *)PLIC_PRIORITY(irq))

void plic_init(void){
    __asm__ volatile("csrs sie, %0"::"r"(1UL<<9));//开外部设备中断
    SET_PRIORITY(UART_IRQ)=1;
}

void plic_init_hart(long hartid){//对当前hart做出各个irq是否相应和相应哪些中断等级的设置
    volatile uint32_t *enable=(volatile uint32_t*)PLIC_ENABLE(hartid);
    volatile uint32_t *threshold=(volatile uint32_t*)PLIC_THRESHOLD(hartid);

    *enable|=1U<<UART_IRQ;
    *threshold=0;
}