#pragma once

#include "risc_type.h"

#define GIGAPAGE_SIZE (1UL<<30)
#define KERNEL_OFFSET 0xffffffc000000000UL

#define PTE_V (1UL<<0)
#define PTE_R (1UL<<1)
#define PTE_W (1UL<<2)
#define PTE_X (1UL<<3)
#define PTE_U (1UL<<4)
#define PTE_G (1UL<<5)
#define PTE_A (1UL<<6)
#define PTE_D (1UL<<7)

#define VPN2(va) (((uint64_t)(va)>>30) & 0x1ffUL)

#define pa2pte(pa) (((uint64_t)(pa)>>12)<<10)//10位权限位
