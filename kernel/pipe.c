#include "kernel.h"

#define PIPE_BUF_SIZE 4096UL
//pipe提供进程间的通信
typedef struct pipe{
    uint8_t buf[PIPE_BUF_SIZE];
    uint64_t read_pos;
    uint64_t write_pos;
    int read_open;
    int write_open;
}pipe;

int64_t pipe_read(vfs_file *vfile,void *buf,size_t len){
    pipe *vpipe=(pipe *)vfile->priv;
    if(!vpipe)return -EINVAL;
    if(!len)return 0;
    uint64_t oldsie=intr_save();
    while(vpipe->write_pos==vpipe->read_pos){
        //睡觉等数据
        if(!vpipe->write_open){
            intr_restore(oldsie);
            return 0;
        }
        sleep((uint64_t)vpipe);
    }

    uint8_t *dst=(uint8_t *)buf;
    size_t can_read=(size_t)(vpipe->write_pos-vpipe->read_pos);
    size_t need_read=(can_read>len)?len:can_read;
    for(size_t i=0;i<need_read;i++){
        dst[i]=vpipe->buf[vpipe->read_pos%PIPE_BUF_SIZE];
        vpipe->read_pos++;//单调递增，pipe缓存可覆盖
    }
    wakeup((uint64_t)vpipe);
    intr_restore(oldsie);
    return (int64_t)need_read;
}

int64_t pipe_write(vfs_file *vfile,const void *buf,size_t len){
    pipe *vpipe=(pipe *)vfile->priv;
    if(!vpipe)return -EINVAL;
    if(!len)return 0;

    const uint8_t *src=(uint8_t *)buf;
    size_t written=0;
    uint64_t oldsie=intr_save();

    while(written<len){
        if(!vpipe->read_open){
            intr_restore(oldsie);
            return (written>0)?written:-EPIPE;
        }
        if(vpipe->write_pos-vpipe->read_pos==PIPE_BUF_SIZE){
            wakeup((uint64_t)vpipe);
            sleep((uint64_t)vpipe);//必须清理缓存了，否则要丢失
            continue;
        }

        size_t space=(size_t)(PIPE_BUF_SIZE-(vpipe->write_pos-vpipe->read_pos));
        size_t chunk=(len-written>space)?space:len-written;
        for(size_t i=0;i<chunk;i++){
            vpipe->buf[vpipe->write_pos%PIPE_BUF_SIZE]=src[written++];
            vpipe->write_pos++;
        }
        wakeup((uint64_t)vpipe);
    }
    intr_restore(oldsie);
    return (int64_t)written;
}

int64_t pipe_no_read(vfs_file *vfile,void *buf,size_t len){
    return -EBADF;
}

int64_t pipe_no_write(vfs_file *vfile,const void *buf,size_t len){
    return -EBADF;
}

int pipe_read_close(vfs_file *vfile){
    pipe *vpipe=(pipe *)vfile->priv;
    if(!vpipe)return 0;
    uint64_t oldsie=intr_save();
    vpipe->read_open=0;
    int if_free=(!vpipe->write_open);
    if(!if_free)wakeup((uint64_t)vpipe);//叫写端别写了
    intr_restore(oldsie);
    if(if_free)kernel_free(vpipe);
    vfile->priv=NULL;
    return 0;
}

int pipe_write_close(vfs_file *vfile){
    pipe *vpipe=(pipe *)vfile->priv;
    if(!vpipe)return 0;
    uint64_t oldsie=intr_save();
    vpipe->write_open=0;
    int if_free=(!vpipe->read_open);
    if(!if_free)wakeup((uint64_t)vpipe);
    intr_restore(oldsie);
    if(if_free)kernel_free(vpipe);
    vfile->priv=NULL;
    return 0;
}

int pipe_stat(vfs_file *vfile,struct kstat *st){
    memset(st,0,sizeof(struct kstat));
    st->st_mode=S_IFIFO | 0600;
    st->st_nlink=1;
    st->st_blksize=PIPE_BUF_SIZE;
    return 0;
}

static const struct vfs_file_ops pipe_read_op={.read=pipe_read,.close=pipe_read_close,.write=pipe_no_write,.stat=pipe_stat,.getdents=NULL};

static const struct vfs_file_ops pipe_write_op={.read=pipe_no_read,.write=pipe_write,.close=pipe_write_close,.getdents=NULL,.stat=pipe_stat};

int16_t pipe_poll_event(vfs_file *vfile,int16_t event){
    pipe *tmp=(pipe *)vfile->priv;
    if(!tmp)return POLLERR;
    int16_t re=0;
    if((vfile->flags & O_ACCMODE)==O_RDONLY){
        if(tmp->write_open==0)re|=POLLHUP | (event & POLLIN);
        if(tmp->write_pos>tmp->read_pos)re|=(event & POLLIN);
    }
    else if((vfile->flags & O_ACCMODE)==O_WRONLY){
        if(tmp->read_open==0)re|=POLLERR;
        if(tmp->write_pos-tmp->read_pos<PIPE_BUF_SIZE)re|=event & POLLOUT;
    }
    return re;
}

int pipe_create(vfs_file **readvfile,vfs_file ** writevfile){
    pipe *vpipe=(pipe *)kernel_kzalloc(sizeof(pipe));
    if(!vpipe)return -ENOMEM;
    vpipe->read_open=1;
    vpipe->write_open=1;

    vfs_file *rf=vfs_file_alloc(VFS_TYPE_PIPE,O_RDONLY,&pipe_read_op,vpipe);
    if(!rf){
        kernel_free(vpipe);
        return -ENOMEM;
    }
    vfs_file *wf=vfs_file_alloc(VFS_TYPE_PIPE,O_WRONLY,&pipe_write_op,vpipe);
    if(!wf){
        kernel_free(vpipe);
        return -ENOMEM;
    }
    strcpy(rf->path,"pipe:[r]");
    strcpy(wf->path,"pipe:[w]");//pipe不走路径，随便填一个
    *readvfile=rf;
    *writevfile=wf;
    return 0;
}
