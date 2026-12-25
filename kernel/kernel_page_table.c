#include "kernel.h"

extern uint64_t va_dtb;//dtb本身就是一个地址，不是指向什么的指针
extern uint64_t start_memory_addr;
extern char _kernel_end_pa[];
extern char _text_top[];
extern char _text_end[];
extern char _rodata_top[];
extern char _rodata_end[];
extern char _data_top[];
extern char _kernel_end[];

volatile uint64_t page_head;
volatile uint64_t page_end;

void PMM_init(void){
    page_head=align_up((uint64_t)(start_memory_addr),4096);//head是小地址
    page_end=align_down((uint64_t)(va_dtb),4096);
    if(page_head>=page_end)panic("no page to be used in PMM_init\n");

    volatile uint64_t *curnode=(uint64_t *)page_head;
    *curnode=(uint64_t)curnode+4096;
    while(*curnode+4096<=page_end){
        curnode=(void *)(*curnode);
        *curnode=(uint64_t)curnode+4096;
        //printf("now node:%p\n",(void *)curnode);
    }
    page_end=(uint64_t)curnode;//end指向的下一地址总是无效的，它本身就是end
    *((uint64_t *)page_end)=0;
    //printf("pagehead:%p,pageend:%p\n",(void *)page_head,(void *)page_end);
}

uint64_t PMM_alloc(void){
    uint64_t cur_page=page_head;
    if(cur_page==0)return 0;

    page_head=*((uint64_t *)(page_head));
    uint64_t *cur_page_ptr=(uint64_t *)cur_page;
    for(int i=0;i<512;i++)cur_page_ptr[i]=0;
    return cur_page;
}

void PMM_free(uint64_t page){
    if(!ifaligned(page,4096)){
        panic("a wrong page ptr free happenned! invalid page ptr:%p\n",(void *)page);
    }
    uint64_t *cur_page_ptr=(uint64_t *)page;
    for(int i=0;i<512;i++)cur_page_ptr[i]=0;
    *((uint64_t *)page)=page_head;
    page_head=page;
}

//walk函数针对4KB设计，或者说pte2pa转换现在根据4KB设计
//但是walk函数只返回pte地址，它只负责查询，对权限的检查不应该在这里做
uint64_t VMM_walk(uint64_t pagetable,uint64_t va,int alloc){//alloc是建表模式，0是查询模式
    switch(alloc){
        case 1:{//建表模式下，pagetable是根页表
            uint64_t *rootpage=(uint64_t *)pagetable;
            if((rootpage[VPN2(va)] & PTE_V)==0){//建表模式下，当前pte未申请
                uint64_t megapage_va=PMM_alloc();
                if(!megapage_va)return 0;
                uint64_t megapage_pa=megapage_va-KERNEL_OFFSET;
                uint64_t megapage_pte=pa2pte(megapage_pa) | PTE_V;//非叶子结点
                rootpage[VPN2(va)]=megapage_pte;

                uint64_t kbpage_va=PMM_alloc();
                if(!kbpage_va)return 0;
                uint64_t kbpage_pa=kbpage_va-KERNEL_OFFSET;
                uint64_t kbpage_pte=pa2pte(kbpage_pa) | PTE_V;
                uint64_t *megapage=(uint64_t *)megapage_va;
                megapage[VPN1(va)]=kbpage_pte;

                return kbpage_va+VPN0(va)*8;
            }
            else{
                uint64_t megapage_pte=rootpage[VPN2(va)];
                uint64_t megapage_pa=leafpte2pa(megapage_pte);
                uint64_t megapage_va=megapage_pa+KERNEL_OFFSET;
                uint64_t *megapage=(uint64_t *)megapage_va;

                if((megapage[VPN1(va)] & PTE_V)==0){
                    uint64_t kbpage_va=PMM_alloc();
                    if(!kbpage_va)return 0;
                    uint64_t kbpage_pa=kbpage_va-KERNEL_OFFSET;
                    uint64_t kbpage_pte=pa2pte(kbpage_pa) | PTE_V;
                    megapage[VPN1(va)]=kbpage_pte;

                    return kbpage_va+VPN0(va)*8;
                }
                else{
                    uint64_t kbpage_pte=megapage[VPN1(va)];
                    uint64_t kbpage_pa=leafpte2pa(kbpage_pte);
                    uint64_t kbpage_va=kbpage_pa+KERNEL_OFFSET;
                    return kbpage_va+VPN0(va)*8;
                }
            }
        }
        case 0:{
            uint64_t *curpage=(uint64_t *)pagetable;//应保证的是，使用到的地址一定是虚存
            uint64_t next_page_pte=curpage[VPN2(va)];
            if((next_page_pte & PTE_V)==0)return 0;

            uint64_t next_page_pa=leafpte2pa(next_page_pte);
            uint64_t next_page_va=next_page_pa+KERNEL_OFFSET;

            curpage=(uint64_t *)next_page_va;
            next_page_pte=curpage[VPN1(va)];
            if((next_page_pte & PTE_V)==0)return 0;

            next_page_pa=leafpte2pa(next_page_pte);
            next_page_va=next_page_pa+KERNEL_OFFSET;

            curpage=(uint64_t *)next_page_va;
            next_page_pte=curpage[VPN0(va)];
            if((next_page_pte & PTE_V)==0)return 0;

            return (uint64_t)(&curpage[VPN0(va)]);
        }
        default:{
            panic("invalid mode for VMM_walk,now pagetable:%p,   va:%p\n",(void *)pagetable,(void *)va);
        }
    }
    return 0;
}

uint64_t mappage(uint64_t pagetable,uint64_t va,uint64_t pa,uint64_t size, uint64_t permission){
    if(size==0)return pagetable;
    uint64_t begin_addr=align_down(va,4096);
    uint64_t end_addr=align_up(va+size,4096);
    uint64_t cur_addr=begin_addr;
    uint64_t cur_pa=align_down(pa,4096);
    while(cur_addr<end_addr){
        uint64_t tmp=VMM_walk(pagetable,cur_addr,1);
        if(!tmp)panic("all page used when mappage!");//这里，之后改成错误码。用户态的事，内核可以正常运行
        uint64_t *pte=(uint64_t *)tmp;
        if(*pte & PTE_V)panic("remap when mappage!");
        *pte=pa2pte(cur_pa) | permission | PTE_A | PTE_D | PTE_V;
        __asm__ volatile("sfence.vma %0, zero"::"r"(cur_addr):"memory");
        cur_addr+=4096UL;
        cur_pa+=4096UL;
    }
    return pagetable;
}

void unmappage(uint64_t pagetable,uint64_t va,uint64_t size,int if_free){
    if(!ifaligned(va,4096) || !ifaligned(size,4096)){
        panic("unmappage: va or size not page-aligned! va=%p, size=%p\n",(void *)va,(void *)size);
    }
    for(uint64_t cur=va;cur<va+size;cur+=4096UL){
        uint64_t tmp=VMM_walk(pagetable,cur,0);
        if(!tmp){//空地址意味着没有分配
            continue;
        }
        uint64_t *pte=(uint64_t *)tmp;
        uint64_t pa=leafpte2pa(*pte);
        *pte=0;
        __asm__ volatile("sfence.vma %0, zero"::"r"(cur):"memory");
        if(if_free)PMM_free(pa+KERNEL_OFFSET);
    }
}

uint64_t kernel_pagetable_init(void){
    uint64_t kernel_pagetable=PMM_alloc();

    mappage(kernel_pagetable,(uint64_t)_text_top,(uint64_t)_text_top-KERNEL_OFFSET,(uint64_t)_text_end-(uint64_t)_text_top,PTE_R | PTE_X);
    mappage(kernel_pagetable,(uint64_t)_rodata_top,(uint64_t)_rodata_top-KERNEL_OFFSET,(uint64_t)_rodata_end-(uint64_t)_rodata_top,PTE_R);
    mappage(kernel_pagetable,(uint64_t)_data_top,(uint64_t)_data_top-KERNEL_OFFSET,(uint64_t)_kernel_end-(uint64_t)_data_top,PTE_R | PTE_W);
    mappage(kernel_pagetable,(uint64_t)_kernel_end,(uint64_t)_kernel_end-KERNEL_OFFSET,va_dtb-(uint64_t)_kernel_end,PTE_R | PTE_W);
    mappage(kernel_pagetable,va_dtb,va_dtb-KERNEL_OFFSET,4096*2,PTE_R | PTE_W);
    mappage(kernel_pagetable,UART_BASE,UART_BASE-KERNEL_OFFSET,0x1000,PTE_R | PTE_W);
    mappage(kernel_pagetable,PLIC_BASE,PLIC_BASE-KERNEL_OFFSET,0x400000,PTE_R | PTE_W);
    mappage(kernel_pagetable,VIRTIO_MMIO_BASE_VA,VIRTIO_MMIO_BASE_PA,VIRTIO_SIZE,PTE_R | PTE_W);

    uint64_t satp_new=(8UL<<60) | ((uint64_t)(kernel_pagetable-KERNEL_OFFSET)>>12);
    __asm__ volatile("csrw satp, %0"::"r"(satp_new):"memory");
    __asm__ volatile("sfence.vma zero, zero":::"memory");

    return kernel_pagetable;
}

