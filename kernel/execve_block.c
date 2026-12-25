#include "kernel.h"
extern process *cur_running_process;

uint64_t prng_state=0x9e3779b97f4a7c15UL;

void fill_random_bytes(uint8_t *buf,size_t len){
    uint64_t t=0;
    __asm__ volatile("csrr %0, time":"=r"(t));
    prng_state^=t + 0x9e3779b97f4a7c15UL;
    for(size_t i=0;i<len;i++){
        uint64_t x=prng_state;
        x^=x>>12;
        x^=x<<25;
        x^=x>>27;
        prng_state=x;
        buf[i]=(uint8_t)((x * 0x2545f4914f6cdd1dUL)>>56);
    }
}

int64_t execve_block(uint64_t path_ptr,uint64_t argv_ptr,uint64_t envp_ptr,trap_frame *cur_trap){
    int64_t ret=0;
    int64_t err=0;
    uint8_t *disk_elf_buf=NULL;
    size_t disk_elf_size=0;
    const uint8_t *elf_buf=NULL;
    size_t elf_size=0;

    if(!path_ptr)return -EFAULT;

    uint64_t tmp_page=PMM_alloc();
    if(tmp_page==0)return -ENOMEM;
    uint8_t *tmp_page_addr=(uint8_t *)tmp_page;
    int done=0;

    char path_tmp[MAX_USER_PATH_STR];
    err=copy_str_from_user(cur_running_process->pagetable,path_tmp,path_ptr,MAX_USER_PATH_STR);
    if(err){
        ret=err;
        goto out_free_tmp_page;
    }

    char abs_path[MAX_PATH];
    err=vfs_resolve_path(cur_running_process,AT_FDCWD,path_tmp,abs_path,sizeof(abs_path));
    if(err){
        ret=err;
        goto out_free_tmp_page;
    }
    if(strcmp(abs_path,"/proc/self/exe")==0 && cur_running_process->exe_path[0]!='\0'){
        strncpy(abs_path,cur_running_process->exe_path,sizeof(abs_path)-1);
        abs_path[sizeof(abs_path)-1]='\0';
    }
    int rd_rc=ext4_vfs_read_whole_file(abs_path,&disk_elf_buf,&disk_elf_size);
    if(rd_rc==-ENOENT && (pseudo_vfs_is_bin_applet(abs_path) || strcmp(abs_path,"/proc/self/exe")==0)){
        char bb_abs[MAX_PATH];
        if(vfs_resolve_path(cur_running_process,AT_FDCWD,"./busybox",bb_abs,sizeof(bb_abs))==0){
            rd_rc=ext4_vfs_read_whole_file(bb_abs,&disk_elf_buf,&disk_elf_size);
            if(rd_rc==0){
                strncpy(abs_path,bb_abs,sizeof(abs_path)-1);
                abs_path[sizeof(abs_path)-1]='\0';
            }
        }
        if(rd_rc==-ENOENT){
            rd_rc=ext4_vfs_read_whole_file("/musl/busybox",&disk_elf_buf,&disk_elf_size);
            if(rd_rc==0)strcpy(abs_path,"/musl/busybox");
        }
    }
    if(rd_rc){
        ret=rd_rc;
        goto out_free_tmp_page;
    }
    elf_buf=disk_elf_buf;
    elf_size=disk_elf_size;

    int is_script=0;
    char interp[MAX_PATH]={0};
    char opt_arg[MAX_PATH]={0};
    if(elf_size>=2 && elf_buf[0]=='#' && elf_buf[1]=='!'){
        int ilen=0;
        int olen=0;
        size_t tmp=2;
        while(tmp<elf_size && ((elf_buf[tmp])==' ' || elf_buf[tmp]=='\t'))tmp++;
        while(tmp<elf_size && elf_buf[tmp]!=' ' && elf_buf[tmp]!='\t' && elf_buf[tmp]!='\r' && elf_buf[tmp]!='\n' && elf_buf[tmp]!='\0'){
            interp[ilen++]=elf_buf[tmp++];
            if(ilen>=MAX_PATH-1)break;
        }
        if(ilen==0){
            ret=-ENOEXEC;
            goto out_free_elf;
        }
        interp[ilen]='\0';
        while(tmp<elf_size && ((elf_buf[tmp])==' ' || elf_buf[tmp]=='\t'))tmp++;
        while(tmp<elf_size && elf_buf[tmp]!=' ' && elf_buf[tmp]!='\t' && elf_buf[tmp]!='\r' && elf_buf[tmp]!='\n' && elf_buf[tmp]!='\0'){
            opt_arg[olen++]=elf_buf[tmp++];
            if(olen>=MAX_PATH-1)break;
        }
        opt_arg[olen]='\0';
        char abs_int[MAX_PATH];
        err=vfs_resolve_path(cur_running_process,AT_FDCWD,interp,abs_int,MAX_PATH);
        if(err<0){
            ret=err;
            goto out_free_elf;
        }
        uint8_t *new_buf=NULL;
        size_t new_size=0;
        err=ext4_vfs_read_whole_file(abs_int,&new_buf,&new_size);
        if(err==-ENOENT){
            if(strcmp(interp,"/bin/busybox")==0 || strcmp(interp,"/busybox")==0){
                err=vfs_resolve_path(cur_running_process,AT_FDCWD,"./busybox",abs_int,MAX_PATH);
            }
            else if(strcmp(interp,"/bin/sh")==0 || strcmp(interp,"/bin/ash")==0){
                if(opt_arg[0]=='\0')strcpy(opt_arg,"sh");
                err=vfs_resolve_path(cur_running_process,AT_FDCWD,"./busybox",abs_int,MAX_PATH);
            }
            if(err==0)err=ext4_vfs_read_whole_file(abs_int,&new_buf,&new_size);
            if(err<0){
                ret=err;
                goto out_free_elf;
            }
        }
        else if(err<0)goto out_free_elf;
        kernel_free(disk_elf_buf);
        disk_elf_buf=new_buf;
        disk_elf_size=new_size;
        elf_buf=disk_elf_buf;
        elf_size=disk_elf_size;
        strncpy(abs_path,abs_int,sizeof(abs_path)-1);
        abs_path[sizeof(abs_path)-1]='\0';
        is_script=1;
    }

    uint64_t argv_num=0;
    int argv_len[MAX_ARG]={0};
    if(is_script){
        int k=0;
        while(interp[k]){
            if(done>=4095){
                ret=-E2BIG;
                goto out_free_elf;
            }
            tmp_page_addr[done++]=interp[k++];
            argv_len[argv_num]++;
        }
        tmp_page_addr[done++]='\0';
        argv_len[argv_num]++;
        argv_num++;
        if(opt_arg[0]!='\0'){
            k=0;
            while(opt_arg[k]){
                if(done>=4095){
                    ret=-E2BIG;
                    goto out_free_elf;
                }
                tmp_page_addr[done++]=opt_arg[k++];
                argv_len[argv_num]++;
            }
            tmp_page_addr[done++]='\0';
            argv_len[argv_num]++;
            argv_num++;
        }
        k=0;
        while(path_tmp[k]){
            if(done>=4095){
                ret=-E2BIG;
                goto out_free_elf;
            }
            tmp_page_addr[done++]=path_tmp[k++];
            argv_len[argv_num]++;
        }
        tmp_page_addr[done++]='\0';
        argv_len[argv_num]++;
        argv_num++;
    }
    if(argv_ptr){
        uint64_t argvi_addr;
        uint8_t argv_tmp[MAX_USER_PATH_STR];
        for(int i=0;i<MAX_ARG && argv_num<MAX_ARG;i++){
            err=copy_from_user(cur_running_process->pagetable,&argvi_addr,argv_ptr+8*i,sizeof(uint64_t));
            if(err){
                ret=err;
                goto out_free_elf;
            }
            if(!argvi_addr)break;
            if(is_script && i==0)continue;
            err=copy_str_from_user(cur_running_process->pagetable,argv_tmp,argvi_addr,MAX_USER_PATH_STR);
            if(err){
                ret=err;
                goto out_free_elf;
            }
            int k=0;
            while(argv_tmp[k]){
                if(done>=4095){
                    ret=-E2BIG;
                    goto out_free_elf;
                }
                tmp_page_addr[done++]=argv_tmp[k++];
                argv_len[argv_num]++;
            }
            tmp_page_addr[done++]='\0';
            argv_len[argv_num]++;
            argv_num++;
        }
        if(argv_num==MAX_ARG){
            err=copy_from_user(cur_running_process->pagetable,&argvi_addr,argv_ptr+8*MAX_ARG,sizeof(uint64_t));
            if(err){
                ret=err;
                goto out_free_elf;
            }
            if(argvi_addr!=0){
                ret=-E2BIG;
                goto out_free_elf;
            }
        }
    }

    uint64_t envp_num=0;
    int envp_len[MAX_ARG]={0};
    if(envp_ptr){
        uint64_t envpi_addr;
        uint8_t envp_tmp[MAX_USER_PATH_STR];
        for(int i=0;i<MAX_ARG;i++){
            err=copy_from_user(cur_running_process->pagetable,&envpi_addr,envp_ptr+8*i,sizeof(uint64_t));
            if(err){
                ret=err;
                goto out_free_elf;
            }
            if(!envpi_addr)break;
            err=copy_str_from_user(cur_running_process->pagetable,envp_tmp,envpi_addr,MAX_USER_PATH_STR);
            if(err){
                ret=err;
                goto out_free_elf;
            }
            int k=0;
            while(envp_tmp[k]){
                if(done>=4095){
                    ret=-E2BIG;
                    goto out_free_elf;
                }
                tmp_page_addr[done++]=envp_tmp[k++];
                envp_len[envp_num]++;
            }
            tmp_page_addr[done++]='\0';
            envp_len[envp_num]++;
            envp_num++;
        }
        if(envp_num==MAX_ARG){
            err=copy_from_user(cur_running_process->pagetable,&envpi_addr,envp_ptr+8*MAX_ARG,sizeof(uint64_t));
            if(err){
                ret=err;
                goto out_free_elf;
            }
            if(envpi_addr!=0){
                ret=-E2BIG;
                goto out_free_elf;
            }
        }
    }

    uint64_t e_entry=0;
    uint64_t new_pagetable=U_mode_pagetable_init();
    if(new_pagetable==0){
        ret=-ENOMEM;
        goto out_free_elf;
    }

    for(uint64_t off=4096UL;off<=MAX_STACK_SIZE;off+=4096UL){
        uint64_t spage=PMM_alloc();
        if(!spage){
            ret=-ENOMEM;
            goto out_free_pagetable;
        }
        mappage(new_pagetable,USER_STACK_TOP-off,spage-KERNEL_OFFSET,4096UL,PTE_A | PTE_D | PTE_R | PTE_V | PTE_W | PTE_U);
    }

    uint64_t new_brk_start=0;
    elf_info einfo={0};
    if(elf_load(new_pagetable,&e_entry,elf_size,(uint64_t)elf_buf,(uint64_t)(elf_buf+elf_size),&new_brk_start,&einfo,ELF_PIE_LOAD_BIAS)){
        ret=-ENOEXEC;
        goto out_free_pagetable;
    }

    uint8_t *interp_buf=NULL;
    size_t interp_size=0;
    uint64_t interp_entry=0;
    uint64_t at_base=0;
    if(einfo.interp[0]!='\0'){
        int64_t err=ext4_vfs_read_whole_file(einfo.interp,&interp_buf,&interp_size);
        if(err<0){
            printf("[execve] interp open failed: %s rc=%ld\n",einfo.interp,(long)err);
            ret=err;
            goto out_free_pagetable;
        }
        uint64_t interp_brk=0;
        if(elf_load(new_pagetable,&interp_entry,interp_size,(uint64_t)interp_buf,(uint64_t)(interp_buf+interp_size),&interp_brk,NULL,ELF_INTERP_BASE)<0){
            printf("[execve] interp elf_load failed: %s size=%lu\n",einfo.interp,(unsigned long)interp_size);
            kernel_free(interp_buf);
            ret=-ENOEXEC;
            goto out_free_pagetable;
        }
        at_base=ELF_INTERP_BASE;
    }
    if(interp_entry)e_entry=interp_entry;
    if(interp_buf)kernel_free(interp_buf);

    int copy_ptr=0;
    uint64_t u_argv[MAX_ARG];
    uint64_t u_envp[MAX_ARG];

    for(uint64_t i=0;i<argv_num;i++){
        uint64_t dst=USER_STACK_TOP-copy_ptr-argv_len[i];
        err=copy_to_user(new_pagetable,dst,(uint8_t *)(tmp_page_addr+copy_ptr),argv_len[i]);
        if(err){
            ret=err;
            goto out_free_pagetable;
        }
        u_argv[i]=dst;
        copy_ptr+=argv_len[i];
    }
    for(uint64_t i=0;i<envp_num;i++){
        uint64_t dst=USER_STACK_TOP-copy_ptr-envp_len[i];
        err=copy_to_user(new_pagetable,dst,(uint8_t *)(tmp_page_addr+copy_ptr),envp_len[i]);
        if(err){
            ret=err;
            goto out_free_pagetable;
        }
        u_envp[i]=dst;
        copy_ptr+=envp_len[i];
    }

    uint64_t u_random=align_down(USER_STACK_TOP-copy_ptr-16UL,16UL);
    uint8_t rand_bytes[16];
    fill_random_bytes(rand_bytes,sizeof(rand_bytes));
    if(u_random<USER_STACK_TOP-MAX_STACK_SIZE){
        ret=-E2BIG;
        goto out_free_pagetable;
    }
    if((err=copy_to_user(new_pagetable,u_random,rand_bytes,sizeof(rand_bytes)))){
        ret=err;
        goto out_free_pagetable;
    }

    uint64_t auxv[][2]={
        {AT_BASE,at_base},
        {AT_PHDR,   einfo.phdr_vaddr},
        {AT_PHENT,  einfo.phent},
        {AT_PHNUM,  einfo.phnum},
        {AT_PAGESZ, 4096UL},
        {AT_ENTRY,  einfo.entry},
        {AT_UID,    0UL},
        {AT_EUID,   0UL},
        {AT_GID,    0UL},
        {AT_EGID,   0UL},
        {AT_SECURE, 0UL},
        {AT_RANDOM, u_random},
        {AT_NULL,   0UL},
    };
    uint64_t auxv_words=sizeof(auxv)/sizeof(uint64_t);
    uint64_t meta_words=1+argv_num+1+envp_num+1+auxv_words;
    uint64_t meta_size=meta_words*sizeof(uint64_t);
    uint64_t user_sp=align_down(u_random-meta_size,16UL);
    if(user_sp<USER_STACK_TOP-MAX_STACK_SIZE){
        ret=-E2BIG;
        goto out_free_pagetable;
    }

    uint64_t pos=0;
    uint64_t zeroval=0;

    if((err=copy_to_user(new_pagetable,user_sp+(pos++)*8,&argv_num,8)))goto err_stack;
    for(uint64_t i=0;i<argv_num;i++){
        if((err=copy_to_user(new_pagetable,user_sp+(pos++)*8,&u_argv[i],8)))goto err_stack;
    }
    if((err=copy_to_user(new_pagetable,user_sp+(pos++)*8,&zeroval,8)))goto err_stack;
    for(uint64_t i=0;i<envp_num;i++){
        if((err=copy_to_user(new_pagetable,user_sp+(pos++)*8,&u_envp[i],8)))goto err_stack;
    }
    if((err=copy_to_user(new_pagetable,user_sp+(pos++)*8,&zeroval,8)))goto err_stack;
    if((err=copy_to_user(new_pagetable,user_sp+pos*8,auxv,sizeof(auxv))))goto err_stack;

    proc_vma_exit(cur_running_process);
    cur_running_process->mmap_end_addr=MMAP_ADDR_START;

    uint64_t old_pagetable=cur_running_process->pagetable;
    cur_running_process->pagetable=new_pagetable;
    cur_running_process->brk=new_brk_start;
    cur_running_process->brk_start=new_brk_start;
    strncpy(cur_running_process->exe_path,abs_path,MAX_PATH-1);
    cur_running_process->exe_path[MAX_PATH-1]='\0';

    uint64_t satp=(8UL<<60) | ((new_pagetable-KERNEL_OFFSET)>>12);
    __asm__ volatile("csrw satp, %0"::"r"(satp):"memory");
    __asm__ volatile("sfence.vma zero, zero":::"memory");
    U_mode_mem_free(old_pagetable);

    if(disk_elf_buf)kernel_free(disk_elf_buf);
    PMM_free(tmp_page);

    uint64_t oldsstatus=cur_trap->sstatus;
    memset(cur_trap,0,sizeof(trap_frame));
    cur_trap->sstatus=oldsstatus | (3UL<<13);
    cur_trap->sepc=e_entry;
    cur_trap->sp=user_sp;
    return 0;

err_stack:
    ret=err;
out_free_pagetable:
    U_mode_mem_free(new_pagetable);
out_free_elf:
    if(disk_elf_buf)kernel_free(disk_elf_buf);
out_free_tmp_page:
    PMM_free(tmp_page);
    return ret;
}