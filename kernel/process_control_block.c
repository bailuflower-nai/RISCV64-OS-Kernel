#include "kernel.h"

extern uint64_t kernel_pagetable;
extern cpu *cur_cpu;

extern void trap_return(trap_frame *cur_trap);
extern void swtch(context *old, context *new);

process all_process[MAX_PROC];
process *cur_running_process=NULL;
uint64_t next_pid=1;

uint64_t U_mode_pagetable_init(void){
    uint64_t U_mode_pagetable=PMM_alloc();
    if(!(U_mode_pagetable))return 0;
    uint64_t *tmp=(uint64_t *)U_mode_pagetable;
    uint64_t *ktmp=(uint64_t *)kernel_pagetable;
    for(int i=256;i<512;i++){
        tmp[i]=ktmp[i];
    }
    return U_mode_pagetable;
}

void U_mode_page_clear(uint64_t pagetable){
    uint64_t *root_page=(uint64_t *)pagetable;
    for(int i=0;i<256;i++){
        uint64_t cur_root_pte=root_page[i];
        if(!(cur_root_pte & PTE_V))continue;
        uint64_t cur_mbpte_va=leafpte2pa(cur_root_pte)+KERNEL_OFFSET;
        uint64_t *mb_page=(uint64_t *)cur_mbpte_va;
        for(int j=0;j<512;j++){
            uint64_t cur_mb_pte=mb_page[j];
            if(!(cur_mb_pte & PTE_V))continue;
            uint64_t cur_kbpte_va=leafpte2pa(cur_mb_pte)+KERNEL_OFFSET;
            uint64_t *kb_page=(uint64_t *)cur_kbpte_va;
            for(int k=0;k<512;k++){
                uint64_t cur_kb_pte=kb_page[k];
                if(!(cur_kb_pte & PTE_V))continue;
                uint64_t cur_mem_va=leafpte2pa(cur_kb_pte)+KERNEL_OFFSET;
                PMM_free(cur_mem_va);
                kb_page[k]=0;
            }
            PMM_free(cur_kbpte_va);
            mb_page[j]=0;
        }
        PMM_free(cur_mbpte_va);
        root_page[i]=0;
    }
}

void U_mode_mem_free(uint64_t pagetable){
    if(cur_running_process && cur_running_process->pagetable==pagetable){
        panic("It is prohibited to free the pagetable that is in use!");
    }
    U_mode_page_clear(pagetable);
    PMM_free(pagetable);
}

int U_mode_pagetable_copy(uint64_t old,uint64_t new){
    uint64_t *root_page=(uint64_t *)old;
    int wrong_flag=0;
    for(int i=0;i<256;i++){
        uint64_t old_root_pte=root_page[i];
        if(!(old_root_pte & PTE_V))continue;
        uint64_t old_mbpte_va=leafpte2pa(old_root_pte)+KERNEL_OFFSET;
        uint64_t *mb_page=(uint64_t *)old_mbpte_va;
        for(int j=0;j<512;j++){
            uint64_t old_mb_pte=mb_page[j];
            if(!(old_mb_pte & PTE_V))continue;
            uint64_t old_kbpte_va=leafpte2pa(old_mb_pte)+KERNEL_OFFSET;
            uint64_t *kb_page=(uint64_t *)old_kbpte_va;
            for(int k=0;k<512;k++){
                uint64_t old_kb_pte=kb_page[k];
                if(!(old_kb_pte & PTE_V))continue;
                uint64_t old_mem_va=leafpte2pa(old_kb_pte)+KERNEL_OFFSET;
                uint64_t va=((uint64_t)i<<30) | ((uint64_t)j<<21) | ((uint64_t)k<<12);
                uint64_t new_kb_pte_ptr=VMM_walk(new,va,1);
                if(new_kb_pte_ptr==0){
                    wrong_flag=1;
                    break;
                }
                uint64_t new_kb_page=PMM_alloc();
                if(new_kb_page==0){
                    wrong_flag=1;
                    break;
                }
                uint64_t *new_pte=(uint64_t *)new_kb_pte_ptr;
                uint64_t *old_ptr=(uint64_t *)old_mem_va;
                uint64_t *new_ptr=(uint64_t *)new_kb_page;
                for(int m=0;m<512;m++)new_ptr[m]=old_ptr[m];
                *new_pte=pa2pte(new_kb_page-KERNEL_OFFSET) | (old_kb_pte & 0x3ff);
            }
            if(wrong_flag)break;
        }
        if(wrong_flag)break;
    }
    if(wrong_flag){
        U_mode_page_clear(new);
        return -1;
    }
    return 0;
}

void init_process(void){
    for(int i=0;i<MAX_PROC;i++){
        all_process[i].state=unused;
        all_process[i].pagetable=0;
        all_process[i].pid=-1;
        all_process[i].trapframe=NULL;
        all_process[i].kernel_stack=0;
        all_process[i].brk_start=0;
        all_process[i].brk=0;
        all_process[i].father=NULL;
        all_process[i].chan=0;
    }
}

process* alloc_child_process(process *father){
    process *curprocess=NULL;
    for(int i=0;i<MAX_PROC;i++){
        if(all_process[i].state==unused){
            curprocess=&(all_process[i]);
            memset(curprocess,0,sizeof(process));
            curprocess->pid=next_pid++;
            break;
        }
    }
    if(!curprocess)return NULL;

    curprocess->pagetable=U_mode_pagetable_init();
    if(curprocess->pagetable==0){
        next_pid--;
        return NULL;
    }

    uint64_t kernel_stack_page=(uint64_t)kernel_kzalloc(KERNEL_STACK_SIZE);
    if(kernel_stack_page==0){
        U_mode_mem_free(curprocess->pagetable);
        curprocess->pagetable=0;
        next_pid--;
        return NULL;
    }

    if(U_mode_pagetable_copy(father->pagetable,curprocess->pagetable)){
        U_mode_mem_free(curprocess->pagetable);
        curprocess->pagetable=0;
        kernel_free((void *)kernel_stack_page);
        next_pid--;
        return NULL;
    }

    curprocess->kernel_stack=kernel_stack_page+KERNEL_STACK_SIZE;//栈向低地址生长

    trap_frame *tmp=(trap_frame*)(curprocess->kernel_stack-FRAME_ALIGN);
    *(tmp)=*(father->trapframe);
    
    tmp->a0=0;
    father->trapframe->a0=curprocess->pid;

    curprocess->brk=father->brk;
    curprocess->brk_start=father->brk_start;

    curprocess->father=father;
    curprocess->trapframe=tmp;
    curprocess->term_sig=0;
    curprocess->rlim_nofile=father->rlim_nofile ? father->rlim_nofile : MAX_FD;
    curprocess->sigmask=father->sigmask;
    strncpy(curprocess->exe_path,father->exe_path,MAX_PATH-1);
    curprocess->exe_path[MAX_PATH-1]='\0';
    vfs_proc_fork(father,curprocess);//子进程继承了父进程的fd，也应该继承他的mmap
    proc_vma_fork(father,curprocess);
    curprocess->mmap_end_addr=father->mmap_end_addr;

    curprocess->context.sp=(uint64_t)tmp;
    curprocess->context.ra=(uint64_t)(trap_return);

    curprocess->state=runnable;

    return curprocess;
}

process* alloc_process(uint64_t user_start,uint64_t user_end){
    process *curprocess=NULL;
    for(int i=0;i<MAX_PROC;i++){
        if(all_process[i].state==unused){
            curprocess=&(all_process[i]);
            memset(curprocess,0,sizeof(process));
            curprocess->pid=next_pid++;
            break;
        }
    }
    if(!curprocess)return NULL;
    curprocess->mmap_end_addr=MMAP_ADDR_START;
    curprocess->rlim_nofile=MAX_FD;
    curprocess->sigmask=0;
    curprocess->term_sig=0;
    uint64_t e_entry=0;//用户进程入口

    curprocess->pagetable=U_mode_pagetable_init();
    if(curprocess->pagetable==0){
        panic("new process pagetable alloc failed! reason:no available memory.\n");
    }

    uint64_t kernel_stack_page=(uint64_t)kernel_kzalloc(KERNEL_STACK_SIZE);
    if(kernel_stack_page==0){
        panic("new process kernel_stack alloc failed! reason:no available memory.\n");
    }
    curprocess->kernel_stack=kernel_stack_page+KERNEL_STACK_SIZE;//栈向低地址生长

    for(uint64_t off=4096UL;off<=MAX_STACK_SIZE;off+=4096UL){
        uint64_t page=PMM_alloc();
        if(!page){
            panic("no available page to be used as user stack in alloc process!\n");
        }
        mappage(curprocess->pagetable,USER_STACK_TOP-off,page-KERNEL_OFFSET,4096UL,PTE_A | PTE_D | PTE_R | PTE_V | PTE_W | PTE_U);
    }

    trap_frame *tmp=(trap_frame*)(curprocess->kernel_stack-FRAME_ALIGN);
    if(elf_load(curprocess->pagetable,&e_entry,(size_t)(user_end-user_start),user_start,user_end,&(curprocess->brk_start),NULL,0)){
        panic("process alloc failed.\ncur process addr start:%p\n",user_start);
    }
    if(curprocess->brk_start)curprocess->brk=curprocess->brk_start;

    vfs_proc_fd_cwd_init(curprocess);

    tmp->sepc=e_entry;
    tmp->sp=USER_STACK_TOP-16;
    
    tmp->sstatus=(1UL<<5);//spie为1
    curprocess->trapframe=tmp;
    tmp->sstatus=(1UL<<5) | (3UL<<13);

    curprocess->context.sp=(uint64_t)tmp;
    curprocess->context.ra=(uint64_t)(trap_return);

    curprocess->state=runnable;

    return curprocess;
}

void proc_vma_fork(process *father,process *child){
    for(int i=0;i<MAX_VMA;i++){
        if(father->vmaset[i].used){
            child->vmaset[i].used=1;
            child->vmaset[i].file=vfs_file_dup(father->vmaset[i].file);
            child->vmaset[i].flag=father->vmaset[i].flag;
            child->vmaset[i].len=father->vmaset[i].len;
            child->vmaset[i].offset=father->vmaset[i].offset;
            child->vmaset[i].prot=father->vmaset[i].prot;
            child->vmaset[i].start=father->vmaset[i].start;
        }
    }
}

vma *proc_vma_alloc(process *proc){
    for(int i=0;i<MAX_VMA;i++){
        if(proc->vmaset[i].used)continue;
        proc->vmaset[i].used=1;
        return &proc->vmaset[i];
    }
    return NULL;
}

vma *proc_find_vma(process *proc,uint64_t addr){
    for(int i=0;i<MAX_VMA;i++){
        if(proc->vmaset[i].used==0)continue;
        if(proc->vmaset[i].start==addr)return &(proc->vmaset[i]);
    }
    return NULL;
}

void proc_vma_free(vma *curvma){
    memset(curvma,0,sizeof(vma));
}

static void proc_vma_writeback_range(process *proc,vma *v,uint64_t wb_start,uint64_t wb_end){
    if(!v || !v->file || !(v->flag & MAP_SHARED) || !(v->prot & MAP_PROT_WRITE))return;
    uint64_t file_end=v->start+v->len;
    if(wb_end>file_end)wb_end=file_end;
    if(wb_end<=wb_start)return;

    uint64_t save_offset=v->file->offset;
    v->file->offset=v->offset+(wb_start-v->start);
    uint64_t cur_addr=wb_start;
    while(cur_addr<wb_end){
        uint64_t page_rem=4096UL-(cur_addr & 0xfffUL);
        uint64_t chunk=(wb_end-cur_addr>page_rem)?page_rem:(wb_end-cur_addr);
        uint64_t pte_addr=VMM_walk(proc->pagetable,cur_addr,0);
        if(pte_addr){
            uint64_t pte=*(uint64_t *)pte_addr;
            void *cur_va=(void *)(leafpte2pa(pte)+KERNEL_OFFSET+(cur_addr & 0xfffUL));
            v->file->ops->write(v->file,cur_va,chunk);
        }
        cur_addr+=chunk;
    }
    v->file->offset=save_offset;
}

static void proc_vma_unmap_range(process *proc,uint64_t ustart,uint64_t uend,int do_writeback){
    if(uend<=ustart)return;
    for(int i=0;i<MAX_VMA;i++){
        vma *v=&proc->vmaset[i];
        if(!v->used)continue;
        uint64_t vstart=v->start;
        uint64_t vend=align_up(v->start+v->len,4096UL);
        if(vend<=ustart || vstart>=uend)continue;

        uint64_t ov_start=(vstart>ustart)?vstart:ustart;
        uint64_t ov_end=(vend<uend)?vend:uend;
        if(do_writeback){
            proc_vma_writeback_range(proc,v,ov_start,ov_end);
        }

        if(ustart<=vstart && uend>=vend){
            if(v->file)vfs_file_close(v->file);
            proc_vma_free(v);
        }
        else if(ustart<=vstart && uend<vend){
            uint64_t delta=uend-vstart;
            v->start=uend;
            v->len=(v->len>delta)?(v->len-delta):0;
            if(v->file)v->offset+=delta;
        }
        else if(ustart>vstart && uend>=vend){
            v->len=ustart-vstart;
        }
        else{
            vma *nv=proc_vma_alloc(proc);
            if(nv){
                nv->start=uend;
                nv->len=(vstart+v->len>uend)?(vstart+v->len-uend):0;
                nv->prot=v->prot;
                nv->flag=v->flag;
                nv->offset=v->file?(v->offset+(uend-vstart)):0;
                nv->file=v->file?vfs_file_dup(v->file):NULL;
            }
            v->len=ustart-vstart;
        }
    }
    unmappage(proc->pagetable,ustart,uend-ustart,1);
    __asm__ volatile("sfence.vma":::"memory");
}

void proc_vma_exit(process *proc){
    for(int i=0;i<MAX_VMA;i++){
        if(proc->vmaset[i].used==0)continue;
        uint64_t s=proc->vmaset[i].start;
        uint64_t e=align_up(s+proc->vmaset[i].len,4096UL);
        proc_vma_unmap_range(proc,s,e,1);
    }
    memset(proc->vmaset,0,sizeof(proc->vmaset));
}

int64_t mmap(void *addr,size_t len,int prot,int flag,int fd,int64_t offset){
    if(len==0 || ((offset & 0xfff)!=0) || offset<0)return -EINVAL;
    size_t aligned_len=align_up(len,4096UL);
    vfs_file *vfile=NULL;
    if(!(flag & MAP_ANONYMOUS)){
        vfile=vfs_fd_get(cur_running_process,fd);
        if(!vfile || !vfile->ops || !vfile->ops->read)return -EBADF;
    }
    uint64_t permission=0;
    if(prot==MAP_PROT_NONE)permission|=PTE_R;
    else{
        permission|=PTE_U;
        if(prot & MAP_PROT_READ)permission|=PTE_R;
        if(prot & MAP_PROT_WRITE)permission|=PTE_W;
        if(prot & MAP_PROT_EXEC)permission|=PTE_X;
    }

    uint64_t start_va;
    if((flag & MAP_FIXED)){
        if(((uint64_t)addr & 0xfff)!=0)return -EINVAL;
        start_va=(uint64_t)addr;
        if(start_va>=USER_VA_MAX || aligned_len>USER_VA_MAX-start_va)return -EINVAL;
        proc_vma_unmap_range(cur_running_process,start_va,start_va+aligned_len,0);
    }
    else{
        start_va=cur_running_process->mmap_end_addr;
        if(start_va>=USER_STACK_TOP-MAX_STACK_SIZE || aligned_len>(USER_STACK_TOP-MAX_STACK_SIZE)-start_va){
            return -ENOMEM;
        }
    }

    vma *curvma=proc_vma_alloc(cur_running_process);
    if(!curvma)return -ENOMEM;

    uint64_t done=0;
    uint64_t save_offset=0;
    if(vfile){
        save_offset=vfile->offset;
        vfile->offset=(uint64_t)offset;
    }
    while(done<aligned_len){
        uint64_t page_va=PMM_alloc();
        if(!page_va){
            unmappage(cur_running_process->pagetable,start_va,done,1);
            proc_vma_free(curvma);
            if(vfile)vfile->offset=save_offset;
            return -ENOMEM;
        }
        if(!(flag & MAP_ANONYMOUS) && done<len){
            size_t cur=(size_t)((len-done>4096UL)?4096UL:(len-done));
            int64_t err=vfile->ops->read(vfile,(void *)page_va,cur);
            if(err<0){
                unmappage(cur_running_process->pagetable,start_va,done,1);
                PMM_free(page_va);
                proc_vma_free(curvma);
                if(vfile)vfile->offset=save_offset;
                return err;
            }
        }
        mappage(cur_running_process->pagetable,start_va+done,page_va-KERNEL_OFFSET,4096,permission);
        done+=4096;
    }
    if(vfile)vfile->offset=save_offset;
    if(!(flag & MAP_FIXED))cur_running_process->mmap_end_addr=start_va+aligned_len;
    if(flag & MAP_ANONYMOUS)curvma->file=NULL;
    else{
        curvma->file=vfile;
        vfs_file_dup(vfile);
    }
    curvma->flag=flag;
    curvma->len=len;
    curvma->offset=offset;
    curvma->prot=prot;
    curvma->start=start_va;
    return (int64_t)start_va;
}

int64_t munmap(void *addr,size_t len){
    if(len==0 || ((uint64_t)addr & 0xfff)!=0)return -EINVAL;
    uint64_t ustart=(uint64_t)addr;
    uint64_t aligned_len=align_up(len,4096UL);
    if(ustart>=USER_VA_MAX || aligned_len>USER_VA_MAX-ustart)return -EINVAL;
    proc_vma_unmap_range(cur_running_process,ustart,ustart+aligned_len,1);
    return 0;
}

int64_t mprotect_range(uint64_t addr,size_t len,int prot){
    if((addr & 0xfffUL)!=0)return -EINVAL;
    if(len==0)return 0;
    size_t aligned_len=align_up(len,4096UL);
    if(addr>=USER_VA_MAX || aligned_len>USER_VA_MAX-addr)return -ENOMEM;

    uint64_t perm=0;
    if(prot==MAP_PROT_NONE){
        perm=PTE_R;
    }
    else{
        perm=PTE_U;
        if(prot & MAP_PROT_READ)perm|=PTE_R;
        if(prot & MAP_PROT_WRITE)perm|=PTE_W;
        if(prot & MAP_PROT_EXEC)perm|=PTE_X;
    }

    for(uint64_t va=addr;va<addr+aligned_len;va+=4096UL){
        uint64_t pte_addr=VMM_walk(cur_running_process->pagetable,va,0);
        if(pte_addr){
            uint64_t *pte=(uint64_t *)pte_addr;
            *pte=(*pte & ~(uint64_t)(PTE_R | PTE_W | PTE_X | PTE_U)) | perm;
            __asm__ volatile("sfence.vma %0, zero"::"r"(va):"memory");
        }
    }
    return 0;
}

void scheduler(void){
    __asm__ volatile("csrci sstatus, 2":::"memory");
    while(1){
        int found=0;
        for(int i=0;i<MAX_PROC;i++){
            if(all_process[i].state==runnable){
                found=1;
                all_process[i].state=running;
                cur_running_process=&(all_process[i]);
                uint64_t satp=(8UL<<60) | ((cur_running_process->pagetable-KERNEL_OFFSET)>>12);//satp计算用实地址
                __asm__ volatile("csrw satp, %0"::"r"(satp):"memory");
                __asm__ volatile("sfence.vma zero, zero":::"memory");

                cur_cpu=cur_running_cpu();
                swtch(&(cur_cpu->context),&(cur_running_process->context));
                cur_running_process=NULL;
                satp=(8UL<<60) | ((kernel_pagetable-KERNEL_OFFSET)>>12);//satp计算用实地址
                __asm__ volatile("csrw satp, %0"::"r"(satp):"memory");
                __asm__ volatile("sfence.vma zero, zero":::"memory");
            }
        }
        if(!found){
            __asm__ volatile("wfi":::"memory");//wfi实际上是由sie与sip的按位与控制的
            __asm__ volatile("csrsi sstatus, 2":::"memory");
            __asm__ volatile("csrci sstatus, 2":::"memory");
        }
    }
}

void sched(void){
    swtch(&(cur_running_process->context),&(cur_cpu->context));
}

void yield(void){
    cur_running_process->state=runnable;
    sched();
}

uint64_t intr_save(void){
    uint64_t oldstatus;
    __asm__ volatile("csrrci %0, sstatus, 2":"=r"(oldstatus)::"memory");
    return oldstatus;
}

void intr_restore(uint64_t oldstatus){
    if(oldstatus & (1UL<<1))__asm__ volatile("csrsi sstatus, 2":::"memory");
}

void sleep(uint64_t chan){
    uint64_t oldstatus=intr_save();
    cur_running_process->state=sleeping;
    cur_running_process->chan=chan;
    sched();//直接切调度器，让当前上下文停留在这里
    cur_running_process->chan=0;
    intr_restore(oldstatus);
}

void wakeup(uint64_t chan){//wake只是叫一声，不会切
    uint64_t oldstatus=intr_save();
    for(int i=0;i<MAX_PROC;i++){
        if(all_process[i].state==sleeping && all_process[i].chan==chan){
            all_process[i].chan=0;
            all_process[i].state=runnable;
        }
    }
    intr_restore(oldstatus);
}
