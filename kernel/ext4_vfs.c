#include "kernel.h"
#include <ext4.h>

static int64_t ext4_file_read(vfs_file *vfile,void *buf,size_t len){
    if((vfile->flags & O_ACCMODE)==O_WRONLY)return -EBADF;
    if(len==0)return 0;
    ext4_file *efile=(ext4_file *)vfile->priv;
    if(vfile->offset>=ext4_fsize(efile))return 0;
    int tmp=ext4_fseek(efile,(int64_t)vfile->offset,SEEK_SET);//重新计算偏移
    if(tmp!=EOK)return -tmp;
    size_t count=0;
    tmp=ext4_fread(efile,buf,len,&count);
    if(tmp!=EOK)return -tmp;
    vfile->offset+=count;
    return (int64_t)count;//返回计数，和用户态一样
}

static int64_t ext4_file_write(vfs_file *vfile,const void *buf,size_t len){
    if((vfile->flags & O_ACCMODE)==O_RDONLY)return -EBADF;
    if(len==0)return 0;
    ext4_file *efile=(ext4_file *)vfile->priv;
    if(vfile->flags & O_APPEND)vfile->offset=ext4_fsize(efile);//末尾写
    int tmp=ext4_fseek(efile,(int64_t)vfile->offset,SEEK_SET);//重新计算偏移
    if(tmp!=EOK)return -tmp;
    size_t count=0;
    tmp=ext4_fwrite(efile,buf,len,&count);
    if(tmp!=EOK)return -tmp;
    vfile->offset+=count;
    return (int64_t)count;
}

static int ext4_file_close(vfs_file *vfile){
    ext4_file *efile=(ext4_file *)vfile->priv;
    if(efile){
        ext4_fclose(efile);
        kernel_free(efile);//这是一个堆上的指针
        vfile->priv=NULL;
    }
    return 0;
}

int ext4_fill_kstat(const char *path,struct kstat *st){
    uint32_t ino=0;
    struct ext4_inode inode;
    memset(&inode,0,sizeof(inode));

    int tmp=ext4_raw_inode_fill(path,&ino,&inode);//读取当前路径的inode号和inode
    if(tmp==ENOENT){
        char fb[MAX_PATH];
        if(vfs_resolve_lib_fallback(path,fb,sizeof(fb))){
            tmp=ext4_raw_inode_fill(fb,&ino,&inode);
        }
    }
    if(tmp!=EOK)return -tmp;

    memset(st,0,sizeof(struct kstat));

    st->st_dev=1;
    st->st_ino=ino;
    st->st_mode=inode.mode;
    st->st_nlink=inode.links_count;
    st->st_uid=inode.uid;
    st->st_gid=inode.gid;
    if((inode.mode & S_IFMT)==S_IFREG){
        st->st_size=(int64_t)(((uint64_t)inode.size_hi<<32) | inode.size_lo);
    }
    else{
        st->st_size=(int64_t)inode.size_lo;
    }
    st->st_blksize=4096;
    st->st_blocks=inode.blocks_count_lo;
    st->st_atime_sec=inode.access_time;
    st->st_mtime_sec=inode.modification_time;
    st->st_ctime_sec=inode.change_inode_time;
    return 0;
}

static int ext4_file_stat(vfs_file *vfile,struct kstat *st){
    int rc=ext4_fill_kstat(vfile->path,st);
    if(rc==-ENOENT && vfile->priv){
        ext4_file *efile=(ext4_file *)vfile->priv;
        memset(st,0,sizeof(struct kstat));
        st->st_dev=1;
        st->st_ino=efile->inode;
        st->st_mode=S_IFREG | 0600;
        st->st_nlink=0;
        st->st_size=(int64_t)ext4_fsize(efile);
        st->st_blksize=4096;
        st->st_blocks=(uint64_t)((st->st_size+511)/512);
        rc=0;
    }
    if(rc==0){
        if(vfile->has_custom_atime){
            st->st_atime_sec=vfile->atime_sec;
            st->st_atime_nsec=vfile->atime_nsec;
        }
        if(vfile->has_custom_mtime){
            st->st_mtime_sec=vfile->mtime_sec;
            st->st_mtime_nsec=vfile->mtime_nsec;
        }
    }
    return rc;
}

static struct vfs_file_ops ext4_file_ops={.read=ext4_file_read,.write=ext4_file_write,.close=ext4_file_close,.stat=ext4_file_stat,.getdents=NULL};//文件不存在目录操作

static int64_t ext4_dir_read(vfs_file *vfile,void *buf,size_t len){
    return -EISDIR;
}

static int64_t ext4_dir_write(vfs_file *vfile,const void *buf,size_t len){
    return -EISDIR;
}

static int ext4_dir_close_fun(vfs_file *vfile){
    ext4_dir *dir=(ext4_dir *)vfile->priv;
    if(dir){
        ext4_dir_close(dir);
        kernel_free(dir);
        vfile->priv=NULL;
    }
    return 0;
}

static int ext4_dir_stat(vfs_file *vfile,struct kstat *st){
    return ext4_fill_kstat(vfile->path,st);
}

static int64_t ext4_dir_getdents(vfs_file *vfile,void *buf,size_t len){
    ext4_dir *dir=(ext4_dir *)vfile->priv;
    uint8_t *out=(uint8_t *)buf;
    size_t pos=0;//当次读取的buf指针
    while(1){//目录读完自然会退出
        uint64_t save_off=dir->next_off;//nextoff指向的是当前要写
        const ext4_direntry *de=ext4_dir_entry_next(dir);//读取的目录项，偏移在此更新
        if(!de)break;
        size_t name_len=de->name_length;
        size_t aligned_len=align_up(offsetof(struct linux_dirent64,d_name)+name_len+1,8UL);
        if(pos+aligned_len>len){
            dir->next_off=save_off;
            if(pos==0)return -EINVAL;
            break;
        }

        //按照linux规范填写
        struct linux_dirent64 *ent=(struct linux_dirent64 *)(out+pos);
        memset(ent,0,aligned_len);
        ent->d_ino=de->inode;
        memcpy(ent->d_name,de->name,name_len);
        ent->d_off=(int64_t)dir->next_off;
        ent->d_reclen=aligned_len;
        ent->d_name[name_len]='\0';
        switch (de->inode_type){
            case EXT4_DE_REG_FILE:ent->d_type=DT_REG;break;
            case EXT4_DE_DIR:ent->d_type=DT_DIR;break;
            case EXT4_DE_CHRDEV:ent->d_type=DT_CHR;break;
            case EXT4_DE_BLKDEV:ent->d_type=DT_BLK;break;
            case EXT4_DE_FIFO:ent->d_type=DT_FIFO;break;
            case EXT4_DE_SYMLINK:ent->d_type=DT_LNK;break;
            default:ent->d_type=DT_UNKNOWN;break;
        }
        pos+=aligned_len;
    }
    vfile->offset=dir->next_off;//更新偏移
    return (int64_t)pos;//返回0时表示全部被读取
}

static struct vfs_file_ops ext4_dir_ops={.read=ext4_dir_read,.write=ext4_dir_write,.close=ext4_dir_close_fun,.stat=ext4_dir_stat,.getdents=ext4_dir_getdents};


int ext4_vfs_is_dir(const char *path){
    return (ext4_inode_exist(path,EXT4_DE_DIR)==EOK)?1:0;
}

int ext4_vfs_open(const char *path,uint32_t flags,uint32_t mode,vfs_file **vfile){
    if(!path || !vfile)return -EINVAL;
    char real_path[MAX_PATH];
    const char *use_path=path;
    int is_dir=ext4_inode_exist(use_path,EXT4_DE_DIR)==EOK;
    if(!is_dir && ext4_inode_exist(use_path,EXT4_DE_REG_FILE)!=EOK &&
       ext4_inode_exist(use_path,EXT4_DE_SYMLINK)!=EOK && !(flags & O_CREAT)){
        if(vfs_resolve_lib_fallback(use_path,real_path,sizeof(real_path))){
            use_path=real_path;
        }
    }
    if(is_dir){
        if((flags & O_CREAT) && (flags & O_EXCL))return -EEXIST;
        if((flags & O_ACCMODE) !=O_RDONLY)return -EISDIR;

        ext4_dir *dir=(ext4_dir *)kernel_kzalloc(sizeof(ext4_dir));
        if(!dir)return -ENOMEM;
        int tmp=ext4_dir_open(dir,use_path);
        if(tmp!=EOK){
            kernel_free(dir);
            return -tmp;
        }
        vfs_file *tmpfile=vfs_file_alloc(VFS_TYPE_DIR,flags,&ext4_dir_ops,dir);
        if(!tmpfile){
            ext4_dir_close(dir);//因为此时dir已经打开，开辟了新的空间
            kernel_free(dir);
            return -ENOMEM;
        }
        strncpy(tmpfile->path,use_path,MAX_PATH-1);
        tmpfile->path[MAX_PATH-1]='\0';//防止路径过长
        *vfile=tmpfile;
        return 0;
    }
    
    int reg_exists=(ext4_inode_exist(use_path,EXT4_DE_REG_FILE)==EOK);
    if(flags & O_DIRECTORY){
        if(reg_exists)return -ENOTDIR;
        return -ENOENT;
    }
    if((flags & O_CREAT) && (flags & O_EXCL) && reg_exists)return -EEXIST;

    ext4_file *efile=(ext4_file *)kernel_kzalloc(sizeof(ext4_file));
    if(!efile)return -ENOMEM;

    int ext4_flag=(int)(flags & (O_ACCMODE | O_CREAT | O_EXCL | O_TRUNC | O_APPEND));
    int tmp=ext4_fopen2(efile,use_path,ext4_flag);
    if(tmp!=EOK){
        kernel_free(efile);
        return -tmp;
    }
    vfs_file *tmpfile=vfs_file_alloc(VFS_TYPE_FILE,flags,&ext4_file_ops,efile);
    if(!tmpfile){
        ext4_fclose(efile);
        kernel_free(efile);
        return -ENOMEM;
    }
    strncpy(tmpfile->path,use_path,MAX_PATH-1);
    tmpfile->path[MAX_PATH-1]='\0';
    if(flags & O_APPEND)tmpfile->offset=ext4_fsize(efile);
    *vfile=tmpfile;
    return 0;
}

int ext4_vfs_mkdir(const char *path,uint32_t mode){
    if(!path)return -EINVAL;
    if(ext4_inode_exist(path,EXT4_DE_DIR)==EOK || ext4_inode_exist(path,EXT4_DE_REG_FILE)==EOK)return -EEXIST;

    int tmp=ext4_dir_mk(path);
    return (tmp==EOK)?0:-tmp;
}

int ext4_vfs_unlink(const char *path,uint32_t flag){
    if(!path)return -EINVAL;
    if(flag & AT_REMOVEDIR){//意味着认为他是删目录操作
        if(ext4_inode_exist(path,EXT4_DE_DIR)!=EOK){
            if(ext4_inode_exist(path,EXT4_DE_REG_FILE)==EOK)return -ENOTDIR;
            return -ENOENT;
        }
        int tmp=ext4_dir_rm(path);
        return (tmp==EOK)?0:-tmp;
    }

    if(ext4_inode_exist(path,EXT4_DE_DIR)==EOK)return -EISDIR;
    int tmp=ext4_fremove(path);
    return (tmp==EOK)?0:-tmp;
}

int ext4_vfs_read_whole_file(const char *path,uint8_t **out_buf,size_t *out_size){
    if(!path || !out_buf || !out_size)return -EINVAL;
    char fb[MAX_PATH];
    const char *use_path=path;
    if(ext4_inode_exist(use_path,EXT4_DE_DIR)==EOK)return -EISDIR;

    ext4_file efile;//直接在栈上开数据，因为要复制到buf里，然后复制到用户pmm
    int tmp=ext4_fopen(&efile,use_path,"rb");
    if(tmp!=EOK && vfs_resolve_lib_fallback(use_path,fb,sizeof(fb))){
        use_path=fb;
        tmp=ext4_fopen(&efile,use_path,"rb");
    }
    if(tmp!=EOK)return -tmp;

    uint64_t filesize=ext4_fsize(&efile);
    if(!filesize || filesize>(8UL*1024UL*1024UL)){//堆大小
        ext4_fclose(&efile);
        return (filesize==0)?-ENOEXEC:-ENOMEM;
    }

    uint8_t *buf=(uint8_t *)kernel_malloc(filesize);
    if(!buf){
        ext4_fclose(&efile);
        return -ENOMEM;
    }

    size_t total=0;
    while(total<filesize){
        size_t done=0;
        tmp=ext4_fread(&efile,buf+total,(size_t)(filesize-total),&done);
        if(tmp!=EOK){
            kernel_free(buf);
            ext4_fclose(&efile);
            return -tmp;
        }
        if(done==0)break;
        total+=done;
    }
    ext4_fclose(&efile);
    *out_buf=buf;
    *out_size=total;
    return 0;
}

int ext4_vfs_ftruncate(vfs_file *vfile,uint64_t length){
    if(!vfile || vfile->ops!=&ext4_file_ops)return -EINVAL;
    if((vfile->flags & O_ACCMODE)==O_RDONLY)return -EINVAL;
    ext4_file *efile=(ext4_file *)vfile->priv;
    if(!efile)return -EBADF;
    int rc=ext4_ftruncate(efile,length);
    return (rc==EOK)?0:-rc;
}

int ext4_vfs_utimens(const char *path,int set_atime,uint32_t atime,int set_mtime,uint32_t mtime){
    if(!path)return -EINVAL;
    if(ext4_inode_exist(path,EXT4_DE_REG_FILE)!=EOK && ext4_inode_exist(path,EXT4_DE_DIR)!=EOK){
        return -ENOENT;
    }
    if(set_atime){
        int rc=ext4_atime_set(path,atime);
        if(rc!=EOK)return -rc;
    }
    if(set_mtime){
        int rc=ext4_mtime_set(path,mtime);
        if(rc!=EOK)return -rc;
    }
    return 0;
}