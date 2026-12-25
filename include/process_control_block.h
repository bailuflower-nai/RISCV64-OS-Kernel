#pragma once

#define CON_OFF_RA 0
#define CON_OFF_SP 8
#define CON_OFF_S0 16
#define CON_OFF_S1 24
#define CON_OFF_S2 32
#define CON_OFF_S3 40
#define CON_OFF_S4 48
#define CON_OFF_S5 56
#define CON_OFF_S6 64
#define CON_OFF_S7 72
#define CON_OFF_S8 80
#define CON_OFF_S9 88
#define CON_OFF_S10 96
#define CON_OFF_S11 104
#define USER_STACK_TOP 0x3fffff0000UL
#define MAX_STACK_SIZE 131072UL
#define KERNEL_STACK_SIZE 16384UL
#define USER_VA_MAX 0x4000000000UL
#define MAX_PROC 64
#define MAX_ARG 64
#define MAX_USER_PATH_STR 256

#define MAP_SHARED 0x01
#define MAP_PRIVATE 0x02
#define MAP_FIXED 0x10
#define MAP_ANONYMOUS 0x20

#define MAP_PROT_NONE 0x0
#define MAP_PROT_READ 0x1
#define MAP_PROT_WRITE 0x2
#define MAP_PROT_EXEC 0x4
#define MAX_VMA 128

#define MMAP_ADDR_START (0x2000000000UL)//mmap向高地址生长

#ifndef __ASSEMBLER__

#include "kernel_page_table.h"
#include "risc_type.h"
#include "ext4.h"
#include "vfs.h"

enum process_state{
    unused,runnable,running,sleeping,zombie
};

typedef struct context{
    uint64_t ra;
    uint64_t sp;
    uint64_t s0,s1,s2,s3,s4,s5,s6,s7,s8,s9,s10,s11;
}context;

typedef struct vma{
    int used;
    uint64_t start;
    size_t len;
    int prot;
    int flag;
    vfs_file *file;
    uint64_t offset;
}vma;

typedef struct process{
    int pid;
    enum process_state state;

    uint64_t pagetable;
    uint64_t kernel_stack;
    trap_frame *trapframe;
    context context;
    
    uint64_t brk_start;
    uint64_t brk;

    struct process *father;
    int exit_code;
    int term_sig;

    uint64_t chan;

    vfs_file *fd_table[MAX_FD];//文件描述符
    uint64_t rlim_nofile;
    uint64_t sigmask;
    char cwd[MAX_PATH];//当前工作目录的绝对路径
    char exe_path[MAX_PATH];

    uint64_t mmap_end_addr;
    vma vmaset[MAX_VMA];

}process;

typedef struct cpu{
    process *process;
    context context;
}cpu;

void init_process(void);

uint64_t U_mode_pagetable_init(void);
void U_mode_mem_free(uint64_t pagetable);
int U_mode_pagetable_copy(uint64_t old,uint64_t new);
process* alloc_process(uint64_t user_start,uint64_t user_end);
process* alloc_child_process(process *father);
void proc_vma_fork(process *father,process *child);
void proc_vma_exit(process *proc);
int64_t mmap(void *addr,size_t len,int prot,int flag,int fd,int64_t offset);
int64_t munmap(void *addr,size_t len);
int64_t mprotect_range(uint64_t addr,size_t len,int prot);

void sched(void);
void yield(void);
void scheduler(void);
void wakeup(uint64_t chan);
void sleep(uint64_t chan);

uint64_t intr_save(void);
void intr_restore(uint64_t oldstatus);

#endif