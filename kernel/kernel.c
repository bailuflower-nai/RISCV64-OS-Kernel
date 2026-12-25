#include "kernel.h"
#include <ext4.h>

extern char _kernel_end[];
extern paddr_t trap_entry[];

mounttable mount_table[MAX_MOUNT];

long cur_hartid;
cpu cpus[CPU_NUM];
cpu *cur_cpu;
uint64_t start_memory_addr;
uint64_t va_dtb;
uint64_t kernel_pagetable;
process *init_proc=NULL;

extern char _initproc_start[];
extern char _initproc_end[];
extern uint64_t heap_begin_addr;


cpu* cur_running_cpu(void){
    uint64_t hartid;
    __asm__ volatile("mv %0, tp":"=r"(hartid));
    return &cpus[hartid];
}

void kernel_init(long hartid){
    cur_hartid=hartid;
    uart_init();
    __asm__ volatile("csrw stvec, %0"::"r"(trap_entry));
    time_init();
    plic_init();
    plic_init_hart(hartid);
    PMM_init();
    kernel_heap_init();
    kernel_pagetable=kernel_pagetable_init();
    virtio_init();
    cur_cpu=cur_running_cpu();
    if(lwext4_mount_root()!=0)panic("ext4 mount fail!\n");
    ext4_dir_mk("/tmp");
    init_process();
}

void kmain(long hartid,uint64_t dtb,uint64_t start_memory){
    heap_begin_addr=start_memory;
    start_memory_addr=start_memory+KERNEL_HEAP_SIZE;
    va_dtb=dtb;
    kernel_init(hartid);

    init_proc=alloc_process((uint64_t)_initproc_start,(uint64_t)_initproc_end);
    scheduler();

    sbi_shutdown();
}