#include "kernel.h"

extern process *cur_running_process;
extern process all_process[MAX_PROC];
extern process *init_proc;
extern mounttable mount_table[MAX_MOUNT];

//syscall的底层逻辑就是做拷贝，copy是用户态和内核态沟通的桥梁

int64_t mount(const char *source,const char *target,const char *fstype,uint64_t flag,const void *data){
    mounttable *curmount=NULL;
    char sour[MAX_PATH];
    int64_t err=copy_str_from_user(cur_running_process->pagetable,sour,(uint64_t)source,MAX_PATH);
    if(err<0)return err;
    char targ[MAX_PATH];
    err=copy_str_from_user(cur_running_process->pagetable,targ,(uint64_t)target,MAX_PATH);
    if(err<0)return err;
    char abs_targ[MAX_PATH];
    err=vfs_resolve_path(cur_running_process,-100,targ,abs_targ,MAX_PATH);
    if(err<0)return err;
    err=ext4_vfs_is_dir(abs_targ);
    if(err<0)return err;
    char fsty[32];
    err=copy_str_from_user(cur_running_process->pagetable,fsty,(uint64_t)fstype,sizeof(fsty));
    if(err<0)return err;
    for(int i=0;i<MAX_MOUNT;i++){
        if(mount_table[i].used)continue;
        curmount=&(mount_table[i]);
        curmount->used=1;
        break;
    }
    if(!curmount)return -ENOMEM;
    strcpy(curmount->source,sour);
    strcpy(curmount->target,abs_targ);
    strcpy(curmount->fstype,fsty);
    curmount->flag=flag;
    return 0;
}

int64_t umount2(const char *target,int flag){
    char targ[MAX_PATH];
    int64_t err=copy_str_from_user(cur_running_process->pagetable,targ,(uint64_t)target,MAX_PATH);
    if(err<0)return err;
    uint8_t abs_targ[MAX_PATH];
    err=vfs_resolve_path(cur_running_process,-100,targ,abs_targ,MAX_PATH);
    if(err<0)return err;
    if(!ext4_vfs_is_dir(abs_targ))return -ENOENT;
    for(int i=0;i<MAX_MOUNT;i++){
        if(!strcmp(mount_table[i].target,abs_targ)){
            memset(&(mount_table[i]),0,sizeof(mounttable));
            return 0;
        }
    }
    return -EINVAL;
}

int64_t copy_from_user(uint64_t pagetable,void * dst,uint64_t src_user,size_t len){
    if(len==0)return 0;
    if(src_user>=USER_VA_MAX || len>USER_VA_MAX-src_user)return -EFAULT;
    uint8_t *kernel_buf=(uint8_t *)dst;
    uint64_t user_va=src_user;
    while(len){
        size_t page_rem=4096UL-(user_va & 0xfff);
        size_t cur=(len>page_rem)?page_rem:len;
        uint64_t pte_addr=VMM_walk(pagetable,user_va,0);
        if(pte_addr==0)return -EFAULT;
        uint64_t pte=*((uint64_t *)pte_addr);
        if(!(pte & PTE_V) || !(pte & PTE_U) || !(pte & PTE_R))return -EFAULT;
        uint8_t *kernel_va=(uint8_t *)(leafpte2pa(pte)+KERNEL_OFFSET+(user_va & 0xfff));
        for(size_t i=0;i<cur;i++){
            kernel_buf[i]=kernel_va[i];
        }
        user_va+=cur;
        len-=cur;
        kernel_buf+=cur;
    }
    return 0;
}

int64_t copy_to_user(uint64_t pagetable,uint64_t dst,const void *src,size_t len){
    if(len==0)return 0;
    if(dst>=USER_VA_MAX || len>USER_VA_MAX-dst)return -EFAULT;
    const uint8_t *src_buf=(const uint8_t *)src;
    uint64_t user_va=dst;
    while(len){
        size_t page_rem=4096UL-(user_va & 0xfff);
        size_t cur=(len>page_rem)?page_rem:len;
        uint64_t pte_addr=VMM_walk(pagetable,user_va,0);
        if(pte_addr==0)return -EFAULT;
        uint64_t pte=*((uint64_t *)pte_addr);
        if(!(pte & PTE_V) || !(pte & PTE_U) || !(pte & PTE_W))return -EFAULT;
        uint8_t *dst_kva=(uint8_t *)(leafpte2pa(pte)+KERNEL_OFFSET+(user_va & 0xfff));
        for(size_t i=0;i<cur;i++){
            dst_kva[i]=src_buf[i];
        }
        user_va+=cur;
        len-=cur;
        src_buf+=cur;
    }
    return 0;
}

int64_t copy_str_from_user(uint64_t pagetable,void *dst,uint64_t src_user,size_t max_len){
    if(max_len==0)return -EINVAL;
    uint8_t *kernel_buf=(uint8_t *)dst;
    uint64_t user_va=src_user;
    uint64_t copyed=0;
    while(copyed<max_len){
        if(user_va>=USER_VA_MAX)return -EFAULT;
        size_t page_rem=4096UL-(user_va & 0xfff);
        size_t cur=(max_len-copyed>page_rem)?page_rem:max_len-copyed;
        uint64_t pte_addr=VMM_walk(pagetable,user_va,0);
        if(pte_addr==0)return -EFAULT;
        uint64_t pte=*((uint64_t *)pte_addr);
        if(!(pte & PTE_V) || !(pte & PTE_U) || !(pte & PTE_R))return -EFAULT;
        uint8_t *kernel_va=(uint8_t *)(leafpte2pa(pte)+KERNEL_OFFSET+(user_va & 0xfff));
        for(size_t i=0;i<cur;i++){
            kernel_buf[i]=kernel_va[i];
            if(kernel_buf[i]=='\0')return 0;
        }
        user_va+=cur;
        copyed+=cur;
        kernel_buf+=cur;
    }
    return -ENAMETOOLONG;
}

uint64_t sys_brk(uint64_t addr){
    if(addr==0)return cur_running_process->brk;
    if(addr<cur_running_process->brk_start)return cur_running_process->brk;
    if(addr>USER_STACK_TOP-MAX_STACK_SIZE)return cur_running_process->brk;
    uint64_t old_end=align_up(cur_running_process->brk,4096UL);
    uint64_t new_end=align_up(addr,4096UL);
    if(new_end==old_end)cur_running_process->brk=addr;
    if(new_end>old_end){
        uint64_t va=old_end;
        while(va<new_end){
            uint64_t page_va=PMM_alloc();
            if(page_va==0){
                if(va>old_end)unmappage(cur_running_process->pagetable,old_end,va-old_end,1);
                return cur_running_process->brk;
            }
            mappage(cur_running_process->pagetable,va,page_va-KERNEL_OFFSET,4096UL,PTE_U | PTE_W | PTE_R);
            va+=4096UL;
        }
        cur_running_process->brk=addr;
    }
    if(new_end<old_end){
        unmappage(cur_running_process->pagetable,new_end,old_end-new_end,1);
        cur_running_process->brk=addr;
    }
    return cur_running_process->brk;
}

static int64_t sys_read(int fd,uint64_t user_buf,size_t count){
    vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
    if(!vfile || !vfile->ops || !vfile->ops->read)return -EBADF;
    if(count==0)return 0;

    uint8_t kbuf[512];
    size_t done=0;
    while(done<count){
        size_t cur=(count-done>sizeof(kbuf))?sizeof(kbuf):(count-done);
        int64_t read=vfile->ops->read(vfile,kbuf,cur);
        if(read<0)return (done>0)?(int64_t)done:read;//没读到
        if(read==0)break;
        int64_t err=copy_to_user(cur_running_process->pagetable,user_buf+done,kbuf,(size_t)read);
        if(err<0)return (done>0)?(int64_t)done:err;
        done+=(size_t)read;
        if(vfile->type==VFS_TYPE_PIPE || vfile->type==VFS_TYPE_CONSOLE || (size_t)read<cur){
            break;
        }
    }
    return (int64_t)done;
}

int64_t sys_write(int fd,uint64_t user_buf,size_t count){
    vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
    if(!vfile || !vfile->ops || !vfile->ops->write)return -EBADF;
    if(count==0)return 0;

    uint8_t kbuf[512];
    size_t done=0;
    while(done<count){
        size_t cur=(count-done>sizeof(kbuf))?sizeof(kbuf):count-done;
        int64_t err=copy_from_user(cur_running_process->pagetable,kbuf,user_buf+done,cur);
        if(err<0)return (done>0)?(int64_t)done:err;
        int64_t written=vfile->ops->write(vfile,kbuf,cur);
        if(written<0)return (done>0)?done:written;
        done+=written;
        if((size_t)written<cur)break;//意味着这一轮出错了
    }
    return (int64_t)done;
}

int64_t sys_openat(int dirfd,uint64_t path_ptr,uint32_t flag,uint32_t mode){
    char path[MAX_PATH];
    int64_t err=copy_str_from_user(cur_running_process->pagetable,path,path_ptr,MAX_PATH);
    if(err<0)return err;//有些函数返回值会为正，以后统一判断返回负才出错
    char abs_path[MAX_PATH];
    err=vfs_resolve_path(cur_running_process,dirfd,path,abs_path,MAX_PATH);
    if(err<0)return err;
    vfs_file *vfile=NULL;
    int prc=pseudo_vfs_open(abs_path,flag,&vfile);
    if(prc<0)return prc;
    if(prc==0){
        err=ext4_vfs_open(abs_path,flag,mode,&vfile);
        if(err<0)return err;
    }

    int fd=vfs_fd_alloc(cur_running_process,vfile,0);//成功返回当前fd,别用非0判断
    if(fd<0){
        vfs_file_close(vfile);
        return fd;
    }
    return fd;
}

int64_t sys_getdents64(int fd,uint64_t user_buf,size_t len){
    vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
    if(!vfile)return -EBADF;
    if(vfile->type!=VFS_TYPE_DIR || !vfile->ops || !vfile->ops->getdents)return -ENOTDIR;
    if(len==0)return 0;
    size_t klen=(len>4096UL)?4096UL:len;//一次只给4096
    uint8_t *kbuf=(uint8_t *)kernel_malloc(klen);
    if(!kbuf)return -ENOMEM;

    int64_t n=vfile->ops->getdents(vfile,kbuf,klen);
    if(n>0){
        int64_t err=copy_to_user(cur_running_process->pagetable,user_buf,kbuf,(size_t)n);
        if(err<0)n=err;
    }
    kernel_free(kbuf);
    return n;//n也有可能出错
}

int64_t sys_getcwd(uint64_t user_buf,size_t size){
    const char *cwd=(cur_running_process->cwd[0]=='\0')?"/":cur_running_process->cwd;
    size_t len=strlen(cwd)+1;//别忘了\0
    if(len>size)return -ERANGE;

    int64_t err=copy_to_user(cur_running_process->pagetable,user_buf,cwd,len);
    if(err<0)return err;
    return (int64_t)len;
}

int64_t sys_chdir(uint64_t path_ptr){
    char path[MAX_PATH];
    int64_t err=copy_str_from_user(cur_running_process->pagetable,path,path_ptr,MAX_PATH);
    if(err<0)return err;

    char abs_path[MAX_PATH];
    err=vfs_resolve_path(cur_running_process,AT_FDCWD,path,abs_path,MAX_PATH);
    if(err<0)return err;

    if(!pseudo_vfs_is_dir(abs_path) && !ext4_vfs_is_dir(abs_path))return -ENOENT;//记得检查是不是

    strncpy(cur_running_process->cwd,abs_path,MAX_PATH-1);
    cur_running_process->cwd[MAX_PATH-1]='\0';
    return 0;
}

int64_t sys_mkdirat(int dirfd,uint64_t path_ptr,uint32_t mode){
    char path[MAX_PATH];
    int64_t err=copy_str_from_user(cur_running_process->pagetable,path,path_ptr,MAX_PATH);
    if(err<0)return err;

    char abs_path[MAX_PATH];
    err=vfs_resolve_path(cur_running_process,dirfd,path,abs_path,MAX_PATH);
    if(err<0)return err;

    return ext4_vfs_mkdir(abs_path,mode);
}

int64_t sys_unlinkat(int dirfd,uint64_t path_ptr,uint32_t flags){
    char path[MAX_PATH];
    int64_t err=copy_str_from_user(cur_running_process->pagetable,path,path_ptr,MAX_PATH);
    if(err<0)return err;

    char abs_path[MAX_PATH];
    err=vfs_resolve_path(cur_running_process,dirfd,path,abs_path,MAX_PATH);
    if(err<0)return err;

    return ext4_vfs_unlink(abs_path,flags);
}

int64_t sys_dup(int oldfd){
    vfs_file *vfile=vfs_fd_get(cur_running_process,oldfd);
    if(!vfile)return -EBADF;
    vfs_file_dup(vfile);//自加refcnt
    int newfd=vfs_fd_alloc(cur_running_process,vfile,0);
    if(newfd<0){
        vfs_file_close(vfile);//refcnt-1
        return newfd;
    }
    return newfd;
}

int64_t sys_dup3(int oldfd,int newfd,uint32_t flag){//覆盖
    vfs_file *vfile=vfs_fd_get(cur_running_process,oldfd);
    int limit=MAX_FD;
    if(cur_running_process->rlim_nofile>0 && cur_running_process->rlim_nofile<(uint64_t)MAX_FD){
        limit=(int)cur_running_process->rlim_nofile;
    }
    if(!vfile || newfd<0 || newfd>=limit)return -EBADF;
    if(oldfd==newfd)return newfd;
    if(cur_running_process->fd_table[newfd]){
        vfs_fd_close(cur_running_process,newfd);
    }
    cur_running_process->fd_table[newfd]=vfs_file_dup(vfile);
    return newfd;
}

int64_t sys_pipe2(uint64_t pipefd_ptr,uint32_t flag){
    vfs_file *readfile,*writefile;
    int tmp=pipe_create(&readfile,&writefile);
    if(tmp<0)return tmp;

    int fds[2];
    fds[0]=vfs_fd_alloc(cur_running_process,readfile,0);
    if(fds[0]<0){
        vfs_file_close(readfile);
        vfs_file_close(writefile);
        return fds[0];
    }
    fds[1]=vfs_fd_alloc(cur_running_process,writefile,0);
    if(fds[1]<0){
        vfs_fd_close(cur_running_process,fds[0]);//fd的close会调用vfile的close
        vfs_file_close(writefile);
        return fds[1];
    }
    int64_t err=copy_to_user(cur_running_process->pagetable,pipefd_ptr,fds,sizeof(fds));
    if(err<0){
        vfs_fd_close(cur_running_process,fds[0]);
        vfs_fd_close(cur_running_process,fds[1]);
        return err;
    }
    return 0;
}

int64_t lseek(int fd,int64_t offset,int whence){
    vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
    if(!vfile)return -EBADF;
    if((vfile->type==VFS_TYPE_PIPE) || (vfile->type==VFS_TYPE_CONSOLE))return -ESPIPE;
    int64_t new_off=0;
    if(whence==SEEK_SET){
        new_off=offset;
        if(new_off<0)return -EINVAL;
        vfile->offset=(uint64_t)new_off;
        return new_off;
    }
    if(whence==SEEK_CUR){
        new_off=(int64_t)vfile->offset+offset;
        if(new_off<0)return -EINVAL;
        vfile->offset=(uint64_t)new_off;
        return new_off;
    }
    if(whence==SEEK_END){
        struct kstat st;
        int64_t tmp=vfile->ops->stat(vfile,&st);
        if(tmp<0)return tmp;
        new_off=offset+st.st_size;
        if(new_off<0)return -EINVAL;
        vfile->offset=new_off;
        return new_off;
    }
    return -EINVAL;
}

int64_t fcntl(int fd,int cmd,uint64_t arg){
    vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
    if(!vfile)return -EBADF;
    if((cmd==F_GETFD) || (cmd==F_SETFD))return 0;
    else if((cmd==F_DUPFD) || (cmd==F_DUPFD_CLOEXEC)){
        vfs_file *new_file=vfs_file_dup(vfile);
        int fd=vfs_fd_alloc(cur_running_process,vfile,(int)arg);
        if(fd<0){
            vfs_file_close(new_file);
            return (int64_t)fd;
        }
        return (int64_t)fd;
    }
    else if(cmd==F_GETFL)return (int64_t)vfile->flags;
    else if(cmd==F_SETFL){
        vfile->flags=(vfile->flags & ~(uint32_t)(O_APPEND | O_NONBLOCK)) | ((uint32_t)arg & (O_APPEND | O_NONBLOCK));
        return 0;
    }
    else return -EINVAL;
}

int64_t sendfile(int out_fd,int in_fd,uint64_t offset_ptr,size_t count){
    vfs_file *out_file=vfs_fd_get(cur_running_process,out_fd);
    if(!out_file || !out_file->ops || !out_file->ops->write)return -EBADF;
    vfs_file *in_file=vfs_fd_get(cur_running_process,in_fd);
    if(!in_file || !in_file->ops || !in_file->ops->read)return -EBADF;
    if(count==0)return 0;
    int64_t err;
    uint64_t save_off;
    int64_t off;
    if(offset_ptr!=0){
        err=copy_from_user(cur_running_process->pagetable,&off,offset_ptr,sizeof(int64_t));
        if(err)return err;
        if(off<0)return -EINVAL;
        save_off=in_file->offset;
        in_file->offset=off;
    }
    uint8_t kbuf[512];
    size_t done=0;
    while(done<count){
        size_t cur=(count-done>sizeof(kbuf))?sizeof(kbuf):count-done;
        err=in_file->ops->read(in_file,kbuf,cur);
        if(err<0)break;
        if(err==0)break;
        err=out_file->ops->write(out_file,kbuf,err);
        if(err<0)break;
        done+=(size_t)err;
    }
    if(err<0){
        if(offset_ptr!=0)in_file->offset=save_off;
        return done>0?done:err;
    }
    if(offset_ptr!=0){
        int64_t after_off=done+off;
        err=copy_to_user(cur_running_process->pagetable,offset_ptr,&after_off,sizeof(int64_t));
        if(err<0){
            in_file->offset=save_off;
            return done>0?done:err;
        }
        in_file->offset=save_off;
    }
    return (int64_t)done;
}

int64_t kill(int pid,int sig){
    if(sig<0 || sig>64)return -EINVAL;
    process *cur=NULL;
    for(size_t i=0;i<MAX_PROC;i++){
        if(all_process[i].state!=unused && all_process[i].pid==pid){
            cur=&all_process[i];
            break;
        }
    }
    if(cur==NULL)return -ESRCH;
    if(sig==0)return 0;
    if(cur==init_proc)return -EPERM;
    if(cur==cur_running_process){
        proc_vma_exit(cur);
        vfs_proc_exit(cur);//关闭所有打开的fd

        cur->state=zombie;
        cur->exit_code=sig+128;
        cur->term_sig=sig;
        int need_wake_init=0;
        for(int i=0;i<MAX_PROC;i++){
            if(all_process[i].state!=unused && all_process[i].father==cur){
                all_process[i].father=init_proc;
                if(all_process[i].state==zombie)need_wake_init=1;
            }
        }
        if(need_wake_init)wakeup((uint64_t)init_proc);
        if(cur->father)wakeup((uint64_t)(cur->father));
        sched();
        panic("zombie process returned from sched!\n");
    }

    for(size_t i=0;i<MAX_VMA;i++){
        if(cur->vmaset[i].used){
            vfs_file_close(cur->vmaset[i].file);
        }
    }
    memset(cur->vmaset,0,sizeof(cur->vmaset));
    vfs_proc_exit(cur);//关闭所有打开的fd
    cur->exit_code=sig+128;
    cur->term_sig=sig;
    cur->state=zombie;
    cur->chan=0;
    int need_wake_init=0;
    for(int i=0;i<MAX_PROC;i++){
        if(all_process[i].state!=unused && all_process[i].father==cur){
            all_process[i].father=init_proc;
            if(all_process[i].state==zombie)need_wake_init=1;
        }
    }
    if(need_wake_init)wakeup((uint64_t)init_proc);
    if(cur->father)wakeup((uint64_t)(cur->father));//此时是父进程在杀子进程，和主动退出不一样
    return 0;
}

struct linux_utsname{
    char sysname[65];
    char nodename[65];
    char release[65];
    char version[65];
    char machine[65];
    char domainname[65];
};

struct linux_timeval {
    uint64_t tv_sec;
    uint64_t tv_usec;
};

struct linux_timespec {
    uint64_t tv_sec;
    uint64_t tv_nsec;
};

struct linux_tms {
    int64_t tms_utime;
    int64_t tms_stime;
    int64_t tms_cutime;
    int64_t tms_cstime;
};

int64_t ppoll(uint64_t fds_ptr,size_t nfds,uint64_t tmo_ptr,uint64_t signask_ptr){
    if(nfds>MAX_FD)return -EINVAL;
    struct linux_timespec tmo;
    uint64_t deadline=0;
    int64_t err;
    if(tmo_ptr!=0){
        err=copy_from_user(cur_running_process->pagetable,&tmo,tmo_ptr,sizeof(tmo));
        if(err<0)return err;
        uint64_t time;
        __asm__ volatile("csrr %0, time":"=r"(time));
        deadline=time+tmo.tv_sec*10000000UL+tmo.tv_nsec/100UL;
    }
    while(1){
        int64_t ready=0;
        for(size_t i=0;i<nfds;i++){
            struct pollfd pfd;
            err=copy_from_user(cur_running_process->pagetable,&pfd,fds_ptr+sizeof(pfd)*i,sizeof(pfd));
            pfd.revents=0;
            if(err<0)return err;
            if(pfd.fd<0){
                err=copy_to_user(cur_running_process->pagetable,fds_ptr+sizeof(pfd)*i,&pfd,sizeof(pfd));
                if(err<0)return err; 
                continue;
            }
            vfs_file *vfile=vfs_fd_get(cur_running_process,pfd.fd);
            if(!vfile)pfd.revents=POLLNVAL;
            else if(vfile->type==VFS_TYPE_PIPE){
                pfd.revents=pipe_poll_event(vfile,pfd.events);
            }
            else{
                pfd.revents=pfd.events & (POLLIN | POLLOUT);
            }
            err=copy_to_user(cur_running_process->pagetable,fds_ptr+sizeof(pfd)*i,&pfd,sizeof(pfd));
            if(err<0)return err;
            if(pfd.revents!=0)ready++;
        }
        if(ready!=0)return ready;
        if(tmo_ptr!=0){
            uint64_t time;
            __asm__ volatile("csrr %0, time":"=r"(time));
            if(time>=deadline)return 0;
        }
        yield();
    }
}

uint64_t nanosleep(uint64_t user_req,uint64_t user_rem){
    struct linux_timespec req;
    int64_t err=copy_from_user(cur_running_process->pagetable,&req,user_req,sizeof(req));
    if(err<0)return (uint64_t)err;
    uint64_t start_time=0;
    __asm__ volatile("csrr %0, time":"=r"(start_time));
    uint64_t wait_cycles=req.tv_sec*10000000UL+req.tv_nsec/100UL;
    while(1){
        uint64_t now_time=0;
        __asm__ volatile("csrr %0, time":"=r"(now_time));
        if(now_time-start_time>=wait_cycles)break;
        yield();
    }
    return 0;
}

static void fill_linux_statfs(struct linux_statfs *sfs){
    memset(sfs,0,sizeof(*sfs));
    sfs->f_type=0xEF53;//EXT4_SUPER_MAGIC
    sfs->f_namelen=255;

    struct ext4_mount_stats ms;
    memset(&ms,0,sizeof(ms));
    if(ext4_mount_point_stats("/",&ms)==EOK && ms.block_size>0){
        sfs->f_bsize=(int64_t)ms.block_size;
        sfs->f_frsize=(int64_t)ms.block_size;
        sfs->f_blocks=ms.blocks_count;
        sfs->f_bfree=ms.free_blocks_count;
        sfs->f_bavail=ms.free_blocks_count;
        sfs->f_files=ms.inodes_count;
        sfs->f_ffree=ms.free_inodes_count;
    }
    else{
        sfs->f_bsize=4096;
        sfs->f_frsize=4096;
        sfs->f_blocks=16384;
        sfs->f_bfree=8192;
        sfs->f_bavail=8192;
        sfs->f_files=4096;
        sfs->f_ffree=2048;
    }
}

static int64_t sys_statfs(uint64_t path_ptr,uint64_t buf_ptr){
    char path[MAX_PATH];
    int64_t err=copy_str_from_user(cur_running_process->pagetable,path,path_ptr,MAX_PATH);
    if(err<0)return err;

    char abs_path[MAX_PATH];
    err=vfs_resolve_path(cur_running_process,AT_FDCWD,path,abs_path,MAX_PATH);
    if(err<0)return err;

    struct kstat kst;
    if(!pseudo_vfs_stat(abs_path,&kst) && ext4_fill_kstat(abs_path,&kst)<0)return -ENOENT;

    struct linux_statfs sfs;
    fill_linux_statfs(&sfs);
    return copy_to_user(cur_running_process->pagetable,buf_ptr,&sfs,sizeof(sfs));
}

static int64_t sys_fstatfs(int fd,uint64_t buf_ptr){
    vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
    if(!vfile)return -EBADF;
    struct linux_statfs sfs;
    fill_linux_statfs(&sfs);
    return copy_to_user(cur_running_process->pagetable,buf_ptr,&sfs,sizeof(sfs));
}

static int64_t sys_pread64(int fd,uint64_t user_buf,size_t count,int64_t offset){
    if(offset<0)return -EINVAL;
    vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
    if(!vfile || !vfile->ops || !vfile->ops->read)return -EBADF;
    if(vfile->type==VFS_TYPE_PIPE || vfile->type==VFS_TYPE_CONSOLE)return -ESPIPE;
    if(count==0)return 0;
    uint64_t save_off=vfile->offset;
    vfile->offset=(uint64_t)offset;
    int64_t ret=sys_read(fd,user_buf,count);
    vfile->offset=save_off;
    return ret;
}

static int64_t sys_pwrite64(int fd,uint64_t user_buf,size_t count,int64_t offset){
    if(offset<0)return -EINVAL;
    vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
    if(!vfile || !vfile->ops || !vfile->ops->write)return -EBADF;
    if(vfile->type==VFS_TYPE_PIPE || vfile->type==VFS_TYPE_CONSOLE)return -ESPIPE;
    if(count==0)return 0;
    uint64_t save_off=vfile->offset;
    vfile->offset=(uint64_t)offset;
    int64_t ret=sys_write(fd,user_buf,count);
    vfile->offset=save_off;
    return ret;
}

static int64_t sys_rt_sigtimedwait(uint64_t uthese_ptr,uint64_t uinfo_ptr,uint64_t uts_ptr,size_t sigsetsize){
    if(sigsetsize!=8)return -EINVAL;
    uint64_t mask=0;
    int64_t err=copy_from_user(cur_running_process->pagetable,&mask,uthese_ptr,sizeof(mask));
    if(err<0)return err;

    int has_timeout=0;
    uint64_t deadline=0;
    if(uts_ptr){
        struct linux_timespec ts;
        err=copy_from_user(cur_running_process->pagetable,&ts,uts_ptr,sizeof(ts));
        if(err<0)return err;
        if((int64_t)ts.tv_sec<0 || ts.tv_nsec>=1000000000UL)return -EINVAL;
        uint64_t now=0;
        __asm__ volatile("csrr %0, time":"=r"(now));
        deadline=now+ts.tv_sec*10000000UL+ts.tv_nsec/100UL;
        has_timeout=1;
    }

    uint64_t sigchld_bit=(1UL<<(SIGCHLD-1));
    while(1){
        if(mask & sigchld_bit){
            for(int i=0;i<MAX_PROC;i++){
                if(all_process[i].state==zombie && all_process[i].father==cur_running_process){
                    if(uinfo_ptr){
                        uint8_t info[128]={0};
                        int32_t signo=SIGCHLD;
                        memcpy(info,&signo,sizeof(signo));
                        err=copy_to_user(cur_running_process->pagetable,uinfo_ptr,info,sizeof(info));
                        if(err<0)return err;
                    }
                    return SIGCHLD;
                }
            }
        }
        if(has_timeout){
            uint64_t now=0;
            __asm__ volatile("csrr %0, time":"=r"(now));
            if(now>=deadline)return -EAGAIN;
        }
        yield();
    }
}

static int64_t sys_sysinfo(uint64_t info_ptr){
    struct linux_sysinfo info;
    memset(&info,0,sizeof(info));

    uint64_t time=0;
    __asm__ volatile("csrr %0, time":"=r"(time));
    info.uptime=(int64_t)(time/10000000UL);

    uint16_t procs=0;
    for(int i=0;i<MAX_PROC;i++){
        if(all_process[i].state!=unused)procs++;
    }
    info.procs=procs;
    info.totalram=128UL*1024UL*1024UL;
    info.freeram=64UL*1024UL*1024UL;
    info.mem_unit=1;

    return copy_to_user(cur_running_process->pagetable,info_ptr,&info,sizeof(info));
}

int64_t renameat2(int olddirfd,uint64_t oldpath_ptr,int newdirfd,uint64_t newpath_ptr,uint32_t flag){
    char old_path[MAX_PATH];
    int64_t tmp=copy_str_from_user(cur_running_process->pagetable,old_path,oldpath_ptr,MAX_PATH);
    if(tmp<0)return tmp;
    char abs_old_path[MAX_PATH];
    tmp=vfs_resolve_path(cur_running_process,olddirfd,old_path,abs_old_path,MAX_PATH);
    if(tmp<0)return tmp;
    char new_path[MAX_PATH];
    tmp=copy_str_from_user(cur_running_process->pagetable,new_path,newpath_ptr,MAX_PATH);
    if(tmp<0)return tmp;
    char abs_new_path[MAX_PATH];
    tmp=vfs_resolve_path(cur_running_process,newdirfd,new_path,abs_new_path,MAX_PATH);
    if(tmp<0)return tmp;
    struct kstat st;
    if(ext4_fill_kstat(abs_new_path,&st)==0 && (flag & 1))return -EEXIST;
    int rc;
    if(ext4_inode_exist(abs_old_path,EXT4_DE_DIR)==EOK){
        rc=ext4_dir_mv(abs_old_path,abs_new_path);
    }
    else{
        rc=ext4_frename(abs_old_path,abs_new_path);
    }
    return (rc==EOK)?0:-rc;
}

#define BOOT_EPOCH_SEC 1800000000UL

int64_t utimensat(int dirfd,uint64_t path_ptr,uint64_t times_ptr,uint32_t flag){
    (void)flag;
    int set_atime=1,set_mtime=1;
    int64_t atime_sec=0,atime_nsec=0;
    int64_t mtime_sec=0,mtime_nsec=0;
    uint64_t now_t=0;
    __asm__ volatile("csrr %0, time":"=r"(now_t));
    int64_t now_sec=(int64_t)(BOOT_EPOCH_SEC+(now_t/10000000UL));
    int64_t now_nsec=(int64_t)((now_t%10000000UL)*100UL);

    if(times_ptr){
        struct linux_timespec ts[2];
        int64_t err=copy_from_user(cur_running_process->pagetable,ts,times_ptr,sizeof(ts));
        if(err<0)return err;
        for(int i=0;i<2;i++){
            if(ts[i].tv_nsec!=UTIME_NOW && ts[i].tv_nsec!=UTIME_OMIT && ts[i].tv_nsec>=1000000000UL){
                return -EINVAL;
            }
        }
        if(ts[0].tv_nsec==UTIME_OMIT)set_atime=0;
        else if(ts[0].tv_nsec==UTIME_NOW){atime_sec=now_sec;atime_nsec=now_nsec;}
        else{atime_sec=(int64_t)ts[0].tv_sec;atime_nsec=(int64_t)ts[0].tv_nsec;}

        if(ts[1].tv_nsec==UTIME_OMIT)set_mtime=0;
        else if(ts[1].tv_nsec==UTIME_NOW){mtime_sec=now_sec;mtime_nsec=now_nsec;}
        else{mtime_sec=(int64_t)ts[1].tv_sec;mtime_nsec=(int64_t)ts[1].tv_nsec;}
    }
    else{
        atime_sec=now_sec;atime_nsec=now_nsec;
        mtime_sec=now_sec;mtime_nsec=now_nsec;
    }

    int by_fd=0;
    vfs_file *fd_vfile=NULL;
    char abs_path[MAX_PATH];
    if(!path_ptr){
        fd_vfile=vfs_fd_get(cur_running_process,dirfd);
        if(!fd_vfile)return -EBADF;
        by_fd=1;
        strncpy(abs_path,fd_vfile->path,MAX_PATH-1);
        abs_path[MAX_PATH-1]='\0';
    }
    else{
        char path[MAX_PATH];
        int64_t tmp=copy_str_from_user(cur_running_process->pagetable,path,path_ptr,MAX_PATH);
        if(tmp<0)return tmp;
        if(path[0]=='\0'){
            fd_vfile=vfs_fd_get(cur_running_process,dirfd);
            if(!fd_vfile)return -EBADF;
            by_fd=1;
            strncpy(abs_path,fd_vfile->path,MAX_PATH-1);
            abs_path[MAX_PATH-1]='\0';
        }
        else{
            tmp=vfs_resolve_path(cur_running_process,dirfd,path,abs_path,MAX_PATH);
            if(tmp<0)return tmp;
        }
    }

    if(by_fd && fd_vfile){
        if(set_atime){
            fd_vfile->has_custom_atime=1;
            fd_vfile->atime_sec=atime_sec;
            fd_vfile->atime_nsec=atime_nsec;
        }
        if(set_mtime){
            fd_vfile->has_custom_mtime=1;
            fd_vfile->mtime_sec=mtime_sec;
            fd_vfile->mtime_nsec=mtime_nsec;
        }
        ext4_vfs_utimens(abs_path,set_atime,(uint32_t)atime_sec,set_mtime,(uint32_t)mtime_sec);
        return 0;
    }

    if(strncmp(abs_path,"/dev/null/",10)==0 || strncmp(abs_path,"/dev/zero/",10)==0){
        return -ENOTDIR;
    }
    struct kstat st;
    if(pseudo_vfs_stat(abs_path,&st))return 0;
    return ext4_vfs_utimens(abs_path,set_atime,(uint32_t)atime_sec,set_mtime,(uint32_t)mtime_sec);
}

int64_t readlinkat(int dirfd,uint64_t path_ptr,uint64_t buf_ptr,size_t bufsize){
    char path[MAX_PATH];
    int64_t tmp=copy_str_from_user(cur_running_process->pagetable,path,path_ptr,MAX_PATH);
    if(tmp<0)return tmp;
    char abs_path[MAX_PATH];
    tmp=vfs_resolve_path(cur_running_process,dirfd,path,abs_path,MAX_PATH);
    if(tmp<0)return tmp;
    if(!strcmp(abs_path,"/proc/self/exe")){
        const char *exe=(cur_running_process->exe_path[0]!='\0')?cur_running_process->exe_path:"/busybox";
        size_t len=strlen(exe);
        if(len>bufsize)len=bufsize;
        tmp=copy_to_user(cur_running_process->pagetable,buf_ptr,exe,len);
        return (tmp<0)?tmp:(int64_t)len;
    }
    return -EINVAL;
}

void sys_call(uint64_t sys_function,trap_frame *cur_trap,uint64_t sepc,uint64_t stval){
    (void)sepc;
    (void)stval;
    switch(sys_function){
        case SYS_fcntl:{
            cur_trap->a0=fcntl((int)cur_trap->a0,(int)cur_trap->a1,cur_trap->a2);
            break;
        }
        case SYS_sendfile:{
            cur_trap->a0=sendfile((int)cur_trap->a0,(int)cur_trap->a1,cur_trap->a2,(size_t)cur_trap->a3);
            break;
        }
        case SYS_ppoll:{
            cur_trap->a0=ppoll(cur_trap->a0,(size_t)cur_trap->a1,cur_trap->a2,cur_trap->a3);
            break;
        }
        case SYS_kill:{
            cur_trap->a0=kill((int)cur_trap->a0,(int)cur_trap->a1);
            break;
        }
        case SYS_getcwd:{
            cur_trap->a0=(uint64_t)sys_getcwd(cur_trap->a0,(size_t)cur_trap->a1);
            break;
        }
        case SYS_dup:{
            cur_trap->a0=(uint64_t)sys_dup((int)cur_trap->a0);
            break;
        }
        case SYS_dup3:{
            cur_trap->a0=(uint64_t)sys_dup3((int)cur_trap->a0,(int)cur_trap->a1,(uint32_t)cur_trap->a2);
            break;
        }
        case SYS_mount:{
            cur_trap->a0=mount((const char *)cur_trap->a0,(const char *)cur_trap->a1,(const char *)cur_trap->a2,(uint64_t)cur_trap->a3,(const void *)cur_trap->a4);
            break;
        }
        case SYS_umount2:{
            cur_trap->a0=umount2((const char *)cur_trap->a0,(int)cur_trap->a1);
            break;
        }
        case SYS_mkdirat:{
            cur_trap->a0=(uint64_t)sys_mkdirat((int)cur_trap->a0,cur_trap->a1,(uint32_t)cur_trap->a2);
            break;
        }
        case SYS_unlinkat:{
            cur_trap->a0=(uint64_t)sys_unlinkat((int)cur_trap->a0,cur_trap->a1,(uint32_t)cur_trap->a2);
            break;
        }
        case SYS_chdir:{
            cur_trap->a0=(uint64_t)sys_chdir(cur_trap->a0);
            break;
        }
        case SYS_openat:{
            cur_trap->a0=(uint64_t)sys_openat((int)cur_trap->a0,cur_trap->a1,(uint32_t)cur_trap->a2,(uint32_t)cur_trap->a3);
            break;
        }
        case SYS_close:{
            cur_trap->a0=(uint64_t)vfs_fd_close(cur_running_process,(int)cur_trap->a0);
            break;
        }
        case SYS_pipe2:{
            cur_trap->a0=(uint64_t)sys_pipe2(cur_trap->a0,(uint32_t)cur_trap->a1);
            break;
        }
        case SYS_getdents64:{
            cur_trap->a0=(uint64_t)sys_getdents64((int)cur_trap->a0,cur_trap->a1,(size_t)cur_trap->a2);
            break;
        }
        case SYS_read:{
            cur_trap->a0=(uint64_t)sys_read((int)cur_trap->a0,cur_trap->a1,(size_t)cur_trap->a2);
            break;
        }
        case SYS_readv:{
            int fd=(int)cur_trap->a0;
            uint64_t count=cur_trap->a2;
            uint64_t read=0;
            int64_t err=0;
            for(size_t i=0;i<count;i++){
                struct iovec cur;
                int64_t tmp=copy_from_user(cur_running_process->pagetable,&cur,(uint64_t)(cur_trap->a1+sizeof(struct iovec)*i),sizeof(struct iovec));
                if(tmp<0){
                    err=tmp;
                    break;
                }
                if(cur.iov_len==0)continue;
                tmp=sys_read(fd,cur.iov_base,(size_t)cur.iov_len);
                if(tmp<0){
                    err=tmp;
                    break;
                }
                read+=(uint64_t)tmp;
                if((size_t)tmp<cur.iov_len)break;
            }
            cur_trap->a0=read>0?read:(uint64_t)err;
            break;
        }
        case SYS_write:{
            cur_trap->a0=(uint64_t)sys_write((int)cur_trap->a0,cur_trap->a1,(size_t)cur_trap->a2);
            break;
        }
        case SYS_writev:{//不连续空间的读写
            int fd=(int)cur_trap->a0;
            uint64_t count=cur_trap->a2;
            int64_t err=0;
            uint64_t write=0;
            for(size_t i=0;i<count;i++){
                struct iovec cur;
                int64_t tmp=copy_from_user(cur_running_process->pagetable,&cur,(uint64_t)(cur_trap->a1+sizeof(struct iovec)*i),sizeof(struct iovec));
                if(tmp<0){
                    err=tmp;
                    break;
                }
                if(cur.iov_len==0)continue;
                tmp=sys_write(fd,cur.iov_base,(size_t)cur.iov_len);
                if(tmp<0){
                    err=tmp;
                    break;
                }
                write+=(uint64_t)tmp;
                if((size_t)tmp<cur.iov_len)break;
            }
            cur_trap->a0=write>0?write:(uint64_t)err;
            break;
        }
        case SYS_lseek:{
            cur_trap->a0=(uint64_t)lseek((int)cur_trap->a0,(int64_t)cur_trap->a1,(int)cur_trap->a2);
            break;
        }
        case SYS_fstat:{
            int fd=(int)cur_trap->a0;
            uint64_t kstat_ptr=cur_trap->a1;
            vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
            if(!vfile || !vfile->ops || !vfile->ops->stat){
                cur_trap->a0=-EBADF;
                break;
            }
            struct kstat tmp;
            int64_t err=vfile->ops->stat(vfile,&tmp);
            if(err<0)cur_trap->a0=err;
            else cur_trap->a0=copy_to_user(cur_running_process->pagetable,kstat_ptr,&tmp,sizeof(struct kstat));
            break;
        }
        case SYS_exit:
        case SYS_exit_group:{
            if(cur_running_process==NULL || cur_running_process==init_proc){
                uart_flush();
                sbi_shutdown();
            }

            proc_vma_exit(cur_running_process);
            vfs_proc_exit(cur_running_process);//关闭所有打开的fd

            cur_running_process->exit_code=(int)cur_trap->a0;
            cur_running_process->term_sig=0;
            cur_running_process->state=zombie;
            int need_wake_init=0;
            for(int i=0;i<MAX_PROC;i++){
                if(all_process[i].state!=unused && all_process[i].father==cur_running_process){
                    all_process[i].father=init_proc;
                    if(all_process[i].state==zombie)need_wake_init=1;
                }
            }
            if(need_wake_init)wakeup((uint64_t)init_proc);
            if(cur_running_process->father)wakeup((uint64_t)(cur_running_process->father));
            sched();
            panic("zombie process returned from sched!\n");
            break;
        }
        case SYS_nanosleep:{//该睡觉啦
            cur_trap->a0=nanosleep(cur_trap->a0,cur_trap->a1);
            break;
        }
        case SYS_clock_nanosleep:{
            int clk_id=(int)cur_trap->a0;
            int flag=(int)cur_trap->a1;
            if(!flag){
                cur_trap->a0=nanosleep(cur_trap->a2,cur_trap->a3);
                break;
            }
            else if(flag & 1){
                struct linux_timespec req;
                int64_t err=copy_from_user(cur_running_process->pagetable,&req,cur_trap->a2,sizeof(req));
                if(err<0){
                    cur_trap->a0=(uint64_t)err;
                    break;
                }
                uint64_t base_cycles=(clk_id==0)?(BOOT_EPOCH_SEC*10000000UL):0UL;
                uint64_t wait_cycles=req.tv_sec*10000000UL+req.tv_nsec/100UL;
                while(1){
                    uint64_t now_time=0;
                    __asm__ volatile("csrr %0, time":"=r"(now_time));
                    if(base_cycles+now_time>=wait_cycles)break;
                    yield();
                }
                cur_trap->a0=0;
                break;
            }
            else{
                cur_trap->a0=(uint64_t)(-EINVAL);
                break;
            }
        }
        case SYS_sched_yield:{
            yield();
            cur_trap->a0=0;
            break;
        }
        case SYS_newfstatat:{
            char path[MAX_PATH];
            int64_t tmp=copy_str_from_user(cur_running_process->pagetable,path,cur_trap->a1,MAX_PATH);
            if(tmp<0){
                cur_trap->a0=(uint64_t)tmp;
                break;
            }
            uint64_t flag=cur_trap->a3;
            if(path[0]=='\0' && (flag & 0x1000)){
                int fd=(int)cur_trap->a0;
                uint64_t kstat_ptr=cur_trap->a2;
                vfs_file *vfile=vfs_fd_get(cur_running_process,fd);
                if(!vfile || !vfile->ops || !vfile->ops->stat){
                    cur_trap->a0=(uint64_t)-EBADF;
                    break;
                }
                struct kstat tmp;
                int64_t err=vfile->ops->stat(vfile,&tmp);
                if(err<0)cur_trap->a0=(uint64_t)err;
                else cur_trap->a0=(uint64_t)copy_to_user(cur_running_process->pagetable,kstat_ptr,&tmp,sizeof(struct kstat));
                break;
            }
            char abs_path[MAX_PATH];
            tmp=vfs_resolve_path(cur_running_process,(int)cur_trap->a0,path,abs_path,MAX_PATH);
            if(tmp<0){
                cur_trap->a0=(uint64_t)tmp;
                break;
            }
            struct kstat st;
            if(!pseudo_vfs_stat(abs_path,&st)){
                tmp=ext4_fill_kstat(abs_path,&st);
                if(tmp<0){
                    cur_trap->a0=(uint64_t)tmp;
                    break;
                }
            }
            tmp=copy_to_user(cur_running_process->pagetable,cur_trap->a2,&st,sizeof(st));
            if(tmp<0){
                cur_trap->a0=(uint64_t)tmp;
                break;
            }
            cur_trap->a0=0;
            break;
        }
        case SYS_faccessat:{
            char path[MAX_PATH];
            int64_t tmp=copy_str_from_user(cur_running_process->pagetable,path,cur_trap->a1,MAX_PATH);
            if(tmp<0){
                cur_trap->a0=(uint64_t)tmp;
                break;
            }
            char abs_path[MAX_PATH];
            tmp=vfs_resolve_path(cur_running_process,(int)cur_trap->a0,path,abs_path,MAX_PATH);
            if(tmp<0){
                cur_trap->a0=(uint64_t)tmp;
                break;
            }
            struct kstat st;
            if(!pseudo_vfs_stat(abs_path,&st) && ext4_fill_kstat(abs_path,&st)<0){
                cur_trap->a0=(uint64_t)(-ENOENT);
                break;
            }
            cur_trap->a0=0;
            break;
        }
        case SYS_renameat2:{
            cur_trap->a0=(uint64_t)renameat2((int)cur_trap->a0,cur_trap->a1,(int)cur_trap->a2,cur_trap->a3,(uint32_t)cur_trap->a4);
            break;
        }
        case SYS_utimensat:{
            cur_trap->a0=(uint64_t)utimensat((int)cur_trap->a0,cur_trap->a1,cur_trap->a2,(uint32_t)cur_trap->a3);
            break;
        }
        case SYS_readlinkat:{
            cur_trap->a0=(uint64_t)readlinkat((int)cur_trap->a0,cur_trap->a1,cur_trap->a2,(size_t)cur_trap->a3);
            break;
        }
        case SYS_times:{//查询tick
            uint64_t ticks=get_cur_tick();
            struct linux_tms tms={.tms_utime=(int64_t)ticks,.tms_stime=(int64_t)ticks,.tms_cutime=0,.tms_cstime=0};
            if(cur_trap->a0){
                int64_t err=copy_to_user(cur_running_process->pagetable,cur_trap->a0,&tms,sizeof(tms));
                if(err<0){
                    cur_trap->a0=(uint64_t)err;
                    break;
                }
            }
            cur_trap->a0=ticks;
            break;
        }
        case SYS_uname:{
            struct linux_utsname u;
            memset(&u,0,sizeof(u));
            strcpy(u.sysname,"Linux");
            strcpy(u.nodename,"oskernel");
            strcpy(u.release,"5.15.0");
            strcpy(u.version,"#1 SMP");
            strcpy(u.machine,"riscv64");
            strcpy(u.domainname,"localdomain");
            cur_trap->a0=(uint64_t)copy_to_user(cur_running_process->pagetable,cur_trap->a0,&u,sizeof(u));
            break;
        }
        case SYS_gettimeofday:{//10mhz
            uint64_t time=0;
            __asm__ volatile("csrr %0, time":"=r"(time));
            struct linux_timeval timeval={.tv_sec=BOOT_EPOCH_SEC+time/10000000UL,.tv_usec=(time%10000000UL)/10UL};
            cur_trap->a0=(uint64_t)copy_to_user(cur_running_process->pagetable,cur_trap->a0,&timeval,sizeof(timeval));
            break;
        }
        case SYS_clock_gettime:{
            int clk_id=(int)cur_trap->a0;
            uint64_t time=0;
            __asm__ volatile("csrr %0, time":"=r"(time));
            uint64_t sec_base=(clk_id==0)?BOOT_EPOCH_SEC:0UL;
            struct linux_timespec timespec={.tv_sec=sec_base+time/10000000UL,.tv_nsec=(time%10000000UL)*100UL};
            cur_trap->a0=copy_to_user(cur_running_process->pagetable,cur_trap->a1,&timespec,sizeof(struct linux_timespec));
            break;
        }
        case SYS_getpid:{
            cur_trap->a0=cur_running_process->pid;
            break;
        }
        case SYS_getppid:{
            if(cur_running_process->father==NULL)cur_trap->a0=0;
            else cur_trap->a0=cur_running_process->father->pid;
            break;
        }
        case SYS_brk:{
            cur_trap->a0=sys_brk(cur_trap->a0);
            break;
        }
        case SYS_mmap:{
            cur_trap->a0=(uint64_t)mmap((void *)cur_trap->a0,(size_t)cur_trap->a1,(int)cur_trap->a2,(int)cur_trap->a3,(int)cur_trap->a4,(int64_t)cur_trap->a5);
            break;
        }
        case SYS_munmap:{
            cur_trap->a0=(uint64_t)munmap((void *)cur_trap->a0,(size_t)cur_trap->a1);
            break;
        }
        case SYS_clone:{
            uint64_t flags=cur_trap->a0;
            if(flags & 0x00010000UL){//CLONE_THREAD: 留待第四阶段多线程实现
                cur_trap->a0=(uint64_t)-ENOSYS;
                break;
            }
            process *tmp=alloc_child_process(cur_running_process);
            if(!tmp){
                cur_trap->a0=-EAGAIN;
                break;
            }
            uint64_t stack_addr=cur_trap->a1;
            if(stack_addr!=0)tmp->trapframe->sp=(uint64_t)stack_addr;
            break;
        }
        case SYS_execve:{
            int64_t ret=execve_block(cur_trap->a0,cur_trap->a1,cur_trap->a2,cur_trap);
            if(ret)cur_trap->a0=(uint64_t)ret;
            break;
        }
        case SYS_wait4:{
            while(1){
                int pid=(int)(cur_trap->a0);
                uint64_t wstatus_addr=cur_trap->a1;
                int options=(int)(cur_trap->a2);
                int has_child=0;
                int child_pid=0;
                int has_zombie_child=0;
                for(int i=0;i<MAX_PROC;i++){
                    process *cur=&(all_process[i]);
                    if(cur->state!=unused && cur->father==cur_running_process && (pid==-1 || pid==0 || cur->pid==pid)){
                        has_child=1;
                        if(cur->state==zombie){
                            has_zombie_child=1;
                            if(wstatus_addr){
                                int status=cur->term_sig?(cur->term_sig & 0x7f):((cur->exit_code & 0xff)<<8);
                                if(copy_to_user(cur_running_process->pagetable,wstatus_addr,&status,sizeof(int))){
                                    cur_trap->a0=-EFAULT;
                                    break;
                                }
                            }
                            child_pid=cur->pid;
                            U_mode_mem_free(cur->pagetable);
                            kernel_free((void *)(cur->kernel_stack-KERNEL_STACK_SIZE));
                            memset(cur,0,sizeof(process));
                            cur->pid=-1;
                            cur_trap->a0=child_pid;
                            break;
                        }
                    }
                }
                if(has_zombie_child)break;
                if(!has_child){
                    cur_trap->a0=-ECHILD;
                    break;
                }
                if(options & 1){
                    cur_trap->a0=0;
                    break;
                }
                sleep((uint64_t)cur_running_process);
            }
            break;
        }
        case SYS_set_tid_address:{
            cur_trap->a0=cur_running_process->pid;
            break;
        }
        case SYS_set_robust_list:{
            cur_trap->a0=0;
            break;
        }
        case SYS_getuid:
        case SYS_geteuid:
        case SYS_getgid:
        case SYS_getegid:
        case SYS_setgid:
        case SYS_setuid:{
            cur_trap->a0=0;
            break;
        }
        case SYS_rt_sigaction:{
            uint64_t oldact_ptr=cur_trap->a2;
            if(oldact_ptr){
                uint8_t zero[32]={0};
                int64_t err=copy_to_user(cur_running_process->pagetable,oldact_ptr,zero,sizeof(zero));
                if(err<0){
                    cur_trap->a0=(uint64_t)err;
                    break;
                }
            }
            cur_trap->a0=0;
            break;
        }
        case SYS_rt_sigprocmask:{
            int how=(int)cur_trap->a0;
            uint64_t set_ptr=cur_trap->a1;
            uint64_t oldset_ptr=cur_trap->a2;
            size_t sigsetsize=(size_t)cur_trap->a3;
            if(sigsetsize!=8){
                cur_trap->a0=(uint64_t)-EINVAL;
                break;
            }
            if(oldset_ptr){
                uint64_t oldmask=cur_running_process->sigmask;
                int64_t err=copy_to_user(cur_running_process->pagetable,oldset_ptr,&oldmask,sizeof(oldmask));
                if(err<0){
                    cur_trap->a0=(uint64_t)err;
                    break;
                }
            }
            if(set_ptr){
                uint64_t newmask=0;
                int64_t err=copy_from_user(cur_running_process->pagetable,&newmask,set_ptr,sizeof(newmask));
                if(err<0){
                    cur_trap->a0=(uint64_t)err;
                    break;
                }
                if(how==SIG_BLOCK)cur_running_process->sigmask|=newmask;
                else if(how==SIG_UNBLOCK)cur_running_process->sigmask&=~newmask;
                else if(how==SIG_SETMASK)cur_running_process->sigmask=newmask;
                else{
                    cur_trap->a0=(uint64_t)-EINVAL;
                    break;
                }
                cur_running_process->sigmask&=~((1UL<<(SIGKILL-1)) | (1UL<<(SIGSTOP-1)));
            }
            cur_trap->a0=0;
            break;
        }
        case SYS_rt_sigtimedwait:{
            cur_trap->a0=(uint64_t)sys_rt_sigtimedwait(cur_trap->a0,cur_trap->a1,cur_trap->a2,(size_t)cur_trap->a3);
            break;
        }
        case SYS_rt_sigreturn:{
            cur_trap->a0=0;
            break;
        }
        case SYS_mprotect:{
            cur_trap->a0=(uint64_t)mprotect_range(cur_trap->a0,(size_t)cur_trap->a1,(int)cur_trap->a2);
            break;
        }
        case SYS_prlimit64:{
            int resource=(int)cur_trap->a1;
            uint64_t new_limit_ptr=cur_trap->a2;
            uint64_t old_limit_ptr=cur_trap->a3;
            uint64_t cur_nofile=cur_running_process->rlim_nofile?cur_running_process->rlim_nofile:MAX_FD;
            if(old_limit_ptr){
                struct rlimit64 rl={RLIM64_INFINITY,RLIM64_INFINITY};
                if(resource==RLIMIT_STACK){
                    rl.rlim_cur=MAX_STACK_SIZE;
                    rl.rlim_max=MAX_STACK_SIZE;
                }
                else if(resource==RLIMIT_NOFILE){
                    rl.rlim_cur=cur_nofile;
                    rl.rlim_max=cur_nofile;
                }
                int64_t err=copy_to_user(cur_running_process->pagetable,old_limit_ptr,&rl,sizeof(rl));
                if(err<0){
                    cur_trap->a0=(uint64_t)err;
                    break;
                }
            }
            if(new_limit_ptr){
                struct rlimit64 nrl;
                int64_t err=copy_from_user(cur_running_process->pagetable,&nrl,new_limit_ptr,sizeof(nrl));
                if(err<0){
                    cur_trap->a0=(uint64_t)err;
                    break;
                }
                if(nrl.rlim_cur>nrl.rlim_max){
                    cur_trap->a0=(uint64_t)-EINVAL;
                    break;
                }
                if(resource==RLIMIT_NOFILE){
                    cur_running_process->rlim_nofile=(nrl.rlim_cur>MAX_FD)?MAX_FD:nrl.rlim_cur;
                }
            }
            cur_trap->a0=0;
            break;
        }
        case SYS_pread64:{
            cur_trap->a0=(uint64_t)sys_pread64((int)cur_trap->a0,cur_trap->a1,(size_t)cur_trap->a2,(int64_t)cur_trap->a3);
            break;
        }
        case SYS_pwrite64:{
            cur_trap->a0=(uint64_t)sys_pwrite64((int)cur_trap->a0,cur_trap->a1,(size_t)cur_trap->a2,(int64_t)cur_trap->a3);
            break;
        }
        case SYS_fstatfs:{
            cur_trap->a0=(uint64_t)sys_fstatfs((int)cur_trap->a0,cur_trap->a1);
            break;
        }
        case SYS_ftruncate:{
            int fd=(int)cur_trap->a0;
            int64_t length=(int64_t)cur_trap->a1;
            if(length<0){
                cur_trap->a0=(uint64_t)-EINVAL;
                break;
            }
            vfs_file *vf=vfs_fd_get(cur_running_process,fd);
            if(!vf){
                cur_trap->a0=(uint64_t)-EBADF;
                break;
            }
            cur_trap->a0=(uint64_t)ext4_vfs_ftruncate(vf,(uint64_t)length);
            break;
        }
        case SYS_setsid:
        case SYS_gettid:{
            cur_trap->a0=(uint64_t)cur_running_process->pid;
            break;
        }
        case SYS_madvise:{
            cur_trap->a0=0;
            break;
        }
        case SYS_ioctl:{
            int curfd=(int)cur_trap->a0;
            vfs_file *vfile=vfs_fd_get(cur_running_process,curfd);
            if(!vfile){
                cur_trap->a0=(uint64_t)-EBADF;
                break;
            }
            uint64_t req=cur_trap->a1;
            uint64_t arg=cur_trap->a2;
            int pio=pseudo_vfs_ioctl(vfile,req,arg);
            if(pio!=1){
                cur_trap->a0=(uint64_t)pio;
                break;
            }
            if(vfile->type!=VFS_TYPE_CONSOLE){
                cur_trap->a0=(uint64_t)-ENOTTY;
                break;
            }
            if(req==TIOCGWINSZ){
                struct winsize win={24,80,0,0};
                int64_t err=copy_to_user(cur_running_process->pagetable,arg,&win,sizeof(struct winsize));
                cur_trap->a0=(err<0)?(uint64_t)err:0;
            }
            else if(req==TCGETS){
                if(arg){
                    char zero[36]={0};
                    int64_t err=copy_to_user(cur_running_process->pagetable,arg,zero,sizeof(zero));
                    cur_trap->a0=(err<0)?(uint64_t)err:0;
                }
                else{
                    cur_trap->a0=0;
                }
            }
            else if(req==TCSETS || req==TCSETSW || req==TCSETSF || req==TIOCSPGRP){
                cur_trap->a0=0;
            }
            else if(req==TIOCGPGRP){
                int pgid=cur_running_process->pid;
                int64_t err=copy_to_user(cur_running_process->pagetable,arg,&pgid,sizeof(pgid));
                cur_trap->a0=(err<0)?(uint64_t)err:0;
            }
            else{
                cur_trap->a0=(uint64_t)-ENOTTY;
            }
            break;
        }
        case SYS_statfs:{
            cur_trap->a0=(uint64_t)sys_statfs(cur_trap->a0,cur_trap->a1);
            break;
        }
        case SYS_sysinfo:{
            cur_trap->a0=(uint64_t)sys_sysinfo(cur_trap->a0);
            break;
        }
        case SYS_syslog:{
            cur_trap->a0=0;
            break;
        }
        case SYS_getrandom:{
            uint64_t buf_ptr=cur_trap->a0;
            size_t buflen=(size_t)cur_trap->a1;
            if(!buflen){
                cur_trap->a0=0;
                break;
            }
            uint8_t kbuf[256];
            size_t done=0;
            int64_t err=0;
            while(done<buflen){
                size_t cur=(buflen-done>sizeof(kbuf))?sizeof(kbuf):(buflen-done);
                fill_random_bytes(kbuf,cur);
                err=copy_to_user(cur_running_process->pagetable,buf_ptr+done,kbuf,cur);
                if(err<0)break;
                done+=cur;
            }
            cur_trap->a0=(err<0)?(uint64_t)err:(uint64_t)done;
            break;
        }
        default:{
            static uint64_t logged_unsup[8]={0};
            if(sys_function<512){
                uint64_t bit=1UL<<(sys_function & 63);
                if(!(logged_unsup[sys_function>>6] & bit)){
                    logged_unsup[sys_function>>6]|=bit;
                    printf("[syscall] unsupported nr=%lu, sepc=%p\n",sys_function,(void *)sepc);
                }
            }
            else{
                printf("[syscall] unsupported nr=%lu, sepc=%p\n",sys_function,(void *)sepc);
            }
            cur_trap->a0=-ENOSYS;
            break;
        }
    }
}
