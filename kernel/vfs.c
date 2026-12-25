#include "kernel.h"

vfs_file * vfs_file_alloc(enum vfs_file_type type,uint32_t flag,const struct vfs_file_ops *op,void *priv){
    vfs_file *vfile=(vfs_file *)kernel_kzalloc(sizeof(vfs_file));
    if(!vfile)return NULL;
    vfile->flags=flag;
    vfile->offset=0;
    vfile->ops=op;//path回去写
    vfile->priv=priv;
    vfile->refcnt=1;
    vfile->type=type;
    return vfile;
}

vfs_file * vfs_file_dup(vfs_file *vfile){//复制，实际是让不同fd指向同一vfsfile然后计数加一,运行时复制
    if(!vfile)return NULL;
    uint64_t oldsie=intr_save();
    vfile->refcnt++;
    intr_restore(oldsie);
    return vfile;
}

void vfs_file_close(vfs_file *vfile){
    if(!vfile)return;
    uint64_t oldsie=intr_save();
    if(vfile->refcnt<=0){
        intr_restore(oldsie);
        panic("invalid refcnt in file close! refcnt:%d\n",vfile->refcnt);
    }
    vfile->refcnt--;
    int if_free=(vfile->refcnt==0);
    intr_restore(oldsie);

    if(if_free){
        if(vfile->ops && vfile->ops->close)vfile->ops->close(vfile);
        kernel_free(vfile);
    }
}

int vfs_fd_alloc(process *proc,vfs_file *vfile,int min_fd){
    if(!proc || !vfile || min_fd<0)return -EINVAL;
    int limit=MAX_FD;
    if(proc->rlim_nofile>0 && proc->rlim_nofile<(uint64_t)MAX_FD){
        limit=(int)proc->rlim_nofile;
    }
    for(int i=min_fd;i<limit;i++){
        if(proc->fd_table[i])continue;
        proc->fd_table[i]=vfile;
        return i;//返回fd，供用户态使用
    }
    return -EMFILE;
}

vfs_file * vfs_fd_get(process *proc,int fd){
    if(!proc || fd<0 || fd>=MAX_FD)return NULL;
    return proc->fd_table[fd];
}

int vfs_fd_close(process *proc,int fd){
    if(!proc || fd<0 || fd>=MAX_FD)return -EBADF;
    vfs_file *vfile=proc->fd_table[fd];
    if(!vfile)return -EBADF;
    proc->fd_table[fd]=NULL;
    vfs_file_close(vfile);
    return 0;
}

static int64_t console_read(vfs_file *vfile,void *buf,size_t len){
    if(!len)return 0;
    uint8_t *dst=(uint8_t *)buf;
    size_t got=0;
    while(got<len){
        long ch=uart_getc();
        if(ch<0){//如果没有返回-1
            if(got>0)break;
            yield();
            continue;
        }
        dst[got++]=ch;
        if(ch=='\n' || ch=='\r')break;
    }
    return (int64_t)got;
}

static int64_t console_write(vfs_file *vfile,const void *buf,size_t len){
    const uint8_t *user_buf=(const uint8_t *)buf;
    for(size_t i=0;i<len;i++)uart_putc(user_buf[i]);
    return (int64_t)len;
}

static int console_close(vfs_file *vfile){//串口并没有关操作
    return 0;
}

static int console_stat(vfs_file *vfile,struct kstat *st){
    memset(st,0,sizeof(struct kstat));
    st->st_dev=1;
    st->st_ino=1;//占位
    st->st_mode=S_IFCHR | 0666;//所有人可读可写
    st->st_nlink=1;
    st->st_blksize=4096;//建议缓冲区大小
    return 0;
}

static const struct vfs_file_ops console_op={.read=console_read,.write=console_write,.stat=console_stat,.close=console_close,.getdents=NULL};

vfs_file * vfs_console_create(uint32_t flag){//读写控制台，所有进程的012fd控制
    vfs_file *vfile=vfs_file_alloc(VFS_TYPE_CONSOLE,flag,&console_op,NULL);
    if(vfile)strcpy(vfile->path,"/dev/console");
    return vfile;
}

void vfs_proc_fd_cwd_init(process *proc){
    for(int i=0;i<MAX_FD;i++)proc->fd_table[i]=NULL;
    strcpy(proc->cwd,"/");//保证绝对路径
    proc->fd_table[0]=vfs_console_create(O_RDONLY);
    proc->fd_table[1]=vfs_console_create(O_WRONLY);
    proc->fd_table[2]=vfs_console_create(O_WRONLY);//三个串口权限不同
    if(!proc->fd_table[0] || !proc->fd_table[1] || !proc->fd_table[2])panic("process init fd table fail!\n");
}

void vfs_proc_fork(process *father,process *child){
    strncpy(child->cwd,father->cwd,MAX_PATH-1);
    child->cwd[MAX_PATH-1]='\0';
    for(int i=0;i<MAX_FD;i++){
        if(father->fd_table[i])child->fd_table[i]=vfs_file_dup(father->fd_table[i]);
        else child->fd_table[i]=NULL;
    }
}

void vfs_proc_exit(process *proc){
    if(!proc)return;
    for(int i=0;i<MAX_FD;i++){
        if(!proc->fd_table[i])continue;
        vfs_file_close(proc->fd_table[i]);//不会返回NULL，因为并不是删除这个文件描述符，他的refcnt可能不为0
        proc->fd_table[i]=NULL;
    }
}

int vfs_resolve_path(process *proc,int dirfd,const char *path,char *abs_path,size_t len){
    //初始时，进程工作在init那里继承过来的/
    if(!proc || !path || !abs_path || len<2)return -EINVAL;
    if(path[0]=='\0')return -ENOENT;
    //先拼成绝对路径起头的
    char combine[MAX_PATH*2];
    if(path[0]=='/'){//本就是绝对路径
        if(strlen(path)>=sizeof(combine))return -ENAMETOOLONG;
        strcpy(combine,path);
    }
    else{//往进程fd或者cwd找
        const char *base=NULL;
        if(dirfd==AT_FDCWD){
            base=(proc->cwd[0]!='\0')?proc->cwd:"/";
        }
        else{
            vfs_file *vfs_dir=vfs_fd_get(proc,dirfd);
            if(!vfs_dir)return -EBADF;
            if(vfs_dir->type!=VFS_TYPE_DIR)return -ENOTDIR;
            base=vfs_dir->path;
        }

        size_t base_len=strlen(base);
        size_t path_len=strlen(path);
        if(base_len+path_len+1>=sizeof(combine))return -ENAMETOOLONG;

        strcpy(combine,base);
        if(base_len==0 || combine[base_len-1]!='/'){//因为path不以绝对路径开头
            combine[base_len]='/';//意味着本就在根目录
            strcpy(combine+base_len+1,path);
        }
        else strcpy(combine+base_len,path);
    }

    const char *part[64];//从combine中拆分，过滤/与.
    size_t part_len[64];
    int depth=0;
    const char *tmp=combine;
    while(*tmp){
        while(*tmp=='/')tmp++;
        if(*tmp=='\0')break;
        const char *start=tmp;
        while(*tmp && *tmp!='/')tmp++;
        size_t cur_len=(size_t)(tmp-start);
        if(cur_len==1 && start[0]=='.')continue;//同级目录
        if(cur_len==2 && start[0]=='.' && start[1]=='.'){
            if(depth>0)depth--;
            continue;
        }
        if(depth>=64)return -ENAMETOOLONG;

        part[depth]=start;
        part_len[depth]=cur_len;
        depth++;
    }

    if(depth==0){
        abs_path[0]='/';
        abs_path[1]='\0';
        return 0;
    }

    size_t pos=0;

    for(int i=0;i<depth;i++){
        if(pos+1+part_len[i]>=len)return -ENAMETOOLONG;

        abs_path[pos++]='/';
        memcpy(abs_path+pos,part[i],part_len[i]);//别用ctrcpy，因为没有'\0'
        pos+=part_len[i];
    }

    abs_path[pos]='\0';
    return 0;
}

static int ext4_path_readable(const char *p){
    return (ext4_inode_exist(p,EXT4_DE_REG_FILE)==EOK ||
            ext4_inode_exist(p,EXT4_DE_SYMLINK)==EOK);
}

int vfs_resolve_lib_fallback(const char *abs_path,char *out_path,size_t cap){
    if(!abs_path || !out_path || cap<32)return 0;
    if(strncmp(abs_path,"/lib/ld-musl",12)==0){
        static const char *const musl_cands[]={
            "/musl/lib/libc.so",
            "/musl/lib/ld-musl-riscv64.so.1",
            "/musl/libc.so",
            "/lib/libc.so",
            "/libc.so",
        };
        for(size_t i=0;i<sizeof(musl_cands)/sizeof(musl_cands[0]);i++){
            if(ext4_path_readable(musl_cands[i])){
                strncpy(out_path,musl_cands[i],cap-1);
                out_path[cap-1]='\0';
                return 1;
            }
        }
        return 0;
    }
    if(strncmp(abs_path,"/lib/ld-linux-riscv64",21)==0){
        static const char *const glibc_cands[]={
            "/glibc/lib/ld-linux-riscv64-lp64d.so.1",
            "/glibc/lib/libc.so.6",
        };
        for(size_t i=0;i<sizeof(glibc_cands)/sizeof(glibc_cands[0]);i++){
            if(ext4_path_readable(glibc_cands[i])){
                strncpy(out_path,glibc_cands[i],cap-1);
                out_path[cap-1]='\0';
                return 1;
            }
        }
        return 0;
    }
    if(strncmp(abs_path,"/lib/",5)==0){
        const char *name=abs_path+5;
        static const char *const dirs[]={"/musl/lib/","/musl/","/glibc/lib/","/glibc/"};
        for(size_t i=0;i<sizeof(dirs)/sizeof(dirs[0]);i++){
            int n=snprintf(out_path,cap,"%s%s",dirs[i],name);
            if(n>0 && (size_t)n<cap && ext4_path_readable(out_path)){
                return 1;
            }
        }
    }
    return 0;
}
