#include "boot_init_pagetable.h"
#include "kernel_plic.h"
#include "UART.h"

extern char _kernel_end_pa[];

__attribute__((section(".text.boot")))//超级大陷阱，这个函数是放在boot段的，写boot的时候要显式地声明真正的boot代码放在0x80200000
uint64_t boot_init_pagetable(long hartid,paddr_t dtb){
    uint64_t root_page=align_up((uint64_t)_kernel_end_pa,4096);
    volatile uint64_t *root_ptr=(uint64_t *)root_page;

    for(int i=0;i<512;i++){
        root_ptr[i]=0;
    }

    uint64_t pa_base=0x80000000UL;
    uint64_t pa_base_leaf=pa2pte(pa_base) | PTE_A | PTE_D | PTE_R | PTE_V | PTE_W | PTE_X;
    root_ptr[VPN2(pa_base)]=pa_base_leaf;

    uint64_t va_base=pa_base+KERNEL_OFFSET;
    root_ptr[VPN2(va_base)]=pa_base_leaf;

    va_base+=GIGAPAGE_SIZE;
    pa_base_leaf=pa2pte(va_base-KERNEL_OFFSET) | PTE_A | PTE_D | PTE_R | PTE_V | PTE_W | PTE_X;
    root_ptr[VPN2(va_base)]=pa_base_leaf;

    uint64_t mmio_base=(uint64_t)(0x00000000UL);
    uint64_t mmio_base_va=mmio_base+KERNEL_OFFSET;
    uint64_t mmio_base_leaf=pa2pte((uint64_t)(mmio_base)) | PTE_A | PTE_D | PTE_R | PTE_V | PTE_W;
    root_ptr[VPN2(mmio_base_va)]=mmio_base_leaf;

    uint64_t satp_new=(8UL<<60) | ((uint64_t)(root_page)>>12);//取ppn,精妙的是现在rootpage是低地址
    __asm__ volatile("csrw satp, %0"::"r"(satp_new):"memory");
    __asm__ volatile("sfence.vma zero, zero":::"memory");//初始化tlb

    return root_page+PAGE_SIZE+KERNEL_OFFSET;
}