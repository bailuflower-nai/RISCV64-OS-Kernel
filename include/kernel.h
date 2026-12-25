#pragma once

#include "risc_type.h"
#include "SBI.h"
#include "UART.h"
#include "trap_frame.h"
#include "kernel_timer.h"
#include "kernel_plic.h"
#include "boot_init_pagetable.h"
#include "kernel_page_table.h"
#include "process_control_block.h"
#include "elf_loader.h"
#include "user_testfile.h"
#include "kernel_heap.h"
#include "error.h"
#include "sys_call.h"
#include "virtio_mmio.h"
#include "lwext4_blkdev.h"
#include "vfs.h"

#define CPU_NUM 8
#define MAX_MOUNT 12

typedef struct mounttable{
    int used;
    char source[MAX_PATH];
    char target[MAX_PATH];
    char fstype[32];
    uint64_t flag;
}mounttable;

int printf(const char *fmt,...);
int snprintf(char *buf,size_t size,const char *fmt,...);
int vsnprintf(char *buf,size_t size,const char *fmt,va_list ap);

__attribute__((noreturn)) void panic(const char *fmt,...);

void *memset(void *ptr,int c,size_t n);
void *memcpy(void *ptr,const void *s,size_t n);
void *memmove(void *ptr,const void *s,size_t n);
int memcmp(const void *s1,const void *s2,size_t n);
size_t strlen(const char *s);
int strcmp(const char *s1,const char *s2);
int strncmp(const char *s1,const char *s2,size_t n);
char *strcpy(char *ptr,const char *s);
char *strncpy(char *ptr,const char *s,size_t n);

cpu* cur_running_cpu(void);
void kmain(long hartid,uint64_t dtb,uint64_t start_memory);