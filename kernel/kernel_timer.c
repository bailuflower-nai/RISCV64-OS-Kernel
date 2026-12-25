#include "kernel.h"

static volatile uint64_t tick=0;
static volatile uint64_t next_time=0;

void time_init(void){//定时器的设置本质上就是开开关和更新时间罢了
    uint64_t curtime;
    __asm__ volatile("csrr %0, time":"=r"(curtime));
    next_time=curtime+TICK_INTERVAL;
    sbi_set_timer(next_time);
    next_time+=TICK_INTERVAL;
    __asm__ volatile("csrs sie, %0"::"r"(1UL<<5));
    __asm__ volatile("csrs sstatus, %0"::"r"(1UL<<1));
}

void time_interrupt(void){
    sbi_set_timer(next_time);
    tick++;
    next_time+=TICK_INTERVAL;
}

uint64_t get_cur_tick(void){
    return tick;
}