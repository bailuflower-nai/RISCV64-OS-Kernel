#include "kernel.h"

#define MAX_CLAIM_PER_TRAP 10

extern long cur_hartid;
extern process *cur_running_process;
extern process all_process[MAX_PROC];
extern process *init_proc;

static void handle_user_fault_or_panic(trap_frame *cur_trap, int sig, uint64_t scause, uint64_t sepc, uint64_t stval){
    int from_user = ((cur_trap->sstatus & (1UL << 8)) == 0);
    if(from_user && cur_running_process != NULL && cur_running_process != init_proc){
        printf("[trap] user fault pid=%d scause=%lu sepc=%p stval=%p -> sig=%d\n",
               cur_running_process->pid, (unsigned long)scause, (void *)sepc, (void *)stval, sig);
        proc_vma_exit(cur_running_process);
        vfs_proc_exit(cur_running_process);
        cur_running_process->exit_code = 128 + sig;
        cur_running_process->term_sig = sig;
        cur_running_process->state = zombie;
        int need_wake_init = 0;
        for(int i = 0; i < MAX_PROC; i++){
            if(all_process[i].state != unused && all_process[i].father == cur_running_process){
                all_process[i].father = init_proc;
                if(all_process[i].state == zombie) need_wake_init = 1;
            }
        }
        if(need_wake_init) wakeup((uint64_t)init_proc);
        if(cur_running_process->father) wakeup((uint64_t)(cur_running_process->father));
        sched();
        panic("zombie process returned from sched!\n");
    }
    panic("scause%lu,  sepc:%p,  stval:%p\n", (unsigned long)scause, (void *)sepc, (void *)stval);
}

void trap(trap_frame *cur_trap){

    uint64_t scause,sepc,stval;
    __asm__ volatile("csrr %0, scause":"=r"(scause):);
    __asm__ volatile("csrr %0, sepc":"=r"(sepc):);
    __asm__ volatile("csrr %0, stval":"=r"(stval):);
    int cause_status=scause>>63;

    if(cause_status){
        switch(scause){
            case ((1UL<<63) | 5):{
                time_interrupt();
                if(cur_running_process!=NULL && cur_running_process->state==running)yield();
                break;
            }
            case ((1UL<<63) | 9):{
                for(int i=0;i<MAX_CLAIM_PER_TRAP;i++){//防止pending位置1后的假中断
                    uint32_t volatile cur_irq=*(uint32_t *)PLIC_CLAIM(cur_hartid);
                    if(!cur_irq)break;
                    switch(cur_irq){
                        case 10:{
                            uart_isr();
                        }
                    }

                    if(cur_irq)*(uint32_t *)PLIC_CLAIM(cur_hartid)=cur_irq;
                }
            }
        }
    }
    else{
        switch(scause){
            case 0:
            case 1:{
                handle_user_fault_or_panic(cur_trap, 11, scause, sepc, stval);
                break;
            }
            case 2:{
                handle_user_fault_or_panic(cur_trap, 4, scause, sepc, stval);
                break;
            }
            case 3:{
                sepc+=4;
                break;
            }
            case 4:
            case 5:
            case 6:
            case 7:{
                handle_user_fault_or_panic(cur_trap, 7, scause, sepc, stval);
                break;
            }
            case 8:{//Umode的ecall，之后要改成加指令长度
                cur_trap->sepc+=4;
                uint64_t sys_function=cur_trap->a7;
                sys_call(sys_function,cur_trap,sepc,stval);
                break;
            }
            case 9:{
                sepc+=4;
                break;
            }
            case 12:
            case 13:
            case 15:{
                handle_user_fault_or_panic(cur_trap, 11, scause, sepc, stval);
                break;
            }
            default:{
                panic("unknown error!,  sepc:%p,  stval:%p\n",sepc,stval);
                break;
            }
        }
    }
    
}

