#pragma once

#include "boot_init_pagetable.h"

#define MEGAPAGE (1UL<<21)
#define KIBPAGE (1UL<<12)

#define VPN0(va) (((uint64_t)(va)>>12) & 0x1ffUL)
#define VPN1(va) (((uint64_t)(va)>>21) & 0x1ffUL)

#define leafpte2pa(pte) ((((uint64_t)(pte)>>10) & 0xfffffffffffUL)<<12)


uint64_t kernel_pagetable_init(void);
void PMM_init(void);
uint64_t PMM_alloc(void);
void PMM_free(uint64_t page);
uint64_t VMM_walk(uint64_t pagetable,uint64_t va,int alloc);
uint64_t mappage(uint64_t pagetable,uint64_t va,uint64_t pa,uint64_t size, uint64_t permission);
void unmappage(uint64_t pagetable,uint64_t va,uint64_t size,int if_free);