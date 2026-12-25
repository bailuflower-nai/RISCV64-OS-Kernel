#pragma once
//s态
#define PLIC_BASE (0x0c000000UL+0xffffffc000000000UL)

#define PLIC_PRIORITY(irq) (PLIC_BASE+4*(irq))
#define PLIC_PENDING(irq) (PLIC_BASE+0x1000+4*((irq)/32))
#define PLIC_ENABLE(hartid) (PLIC_BASE+0x2080+0x100*(hartid))
#define PLIC_THRESHOLD(hartid) (PLIC_BASE+0x201000+0x2000*(hartid))
#define PLIC_CLAIM(hartid) (PLIC_BASE+0x201004+0x2000*(hartid))

void plic_init(void);
void plic_init_hart(long hartid);
