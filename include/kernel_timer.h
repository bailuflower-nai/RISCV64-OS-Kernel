#pragma once

#define TIMEBASE_F 10000000UL
#define TIME_HZ 100

#define TICK_INTERVAL TIMEBASE_F/TIME_HZ

#include "risc_type.h"

void time_init(void);
void time_interrupt(void);
uint64_t get_cur_tick(void);