#pragma once

#include "risc_type.h"

#define SBI_EXT_SET_TIMER        0x00   
#define SBI_EXT_CONSOLE_PUTCHAR  0x01        
#define SBI_EXT_CONSOLE_GETCHAR  0x02      
#define SBI_EXT_SHUTDOWN         0x08       
#define SBI_EXT_SRST             0x53525354UL
#define SBI_EXT_DBCN             0x4442434EUL

struct sbiret{
    long error;
    long value;
};

void sbi_set_timer(uint64_t stime);

void sbi_console_putchar(char ch);
long sbi_console_getchar(void);

struct sbiret sbi_call(long a0,long a1,long a2,long a3,long a4,long a5,long fid,long eid);
__attribute__((noreturn)) void sbi_shutdown();