#pragma once

#include "risc_type.h"

#define MAX_FD          128  
#define MAX_PATH        256
#define AT_FDCWD        (-100)
#define AT_REMOVEDIR    0x200
#ifndef O_RDONLY
#define O_RDONLY        0x000
#endif
#ifndef O_WRONLY
#define O_WRONLY        0x001
#endif
#ifndef O_RDWR
#define O_RDWR          0x002
#endif
#define O_ACCMODE       0x003
#ifndef O_CREAT
#define O_CREAT         0x040
#endif
#ifndef O_EXCL
#define O_EXCL          0x080
#endif
#ifndef O_TRUNC
#define O_TRUNC         0x200
#endif
#ifndef O_APPEND
#define O_APPEND        0x400
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK      0x800
#endif
#ifndef O_DIRECTORY
#define O_DIRECTORY     0x10000
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC       0x80000
#endif

#define S_IFMT          0170000U
#define S_IFIFO         0010000U
#define S_IFCHR         0020000U
#define S_IFDIR         0040000U
#define S_IFREG         0100000U
#define S_IFLNK         0120000U

#define DT_UNKNOWN      0
#define DT_FIFO         1
#define DT_CHR          2
#define DT_DIR          4
#define DT_BLK          6
#define DT_REG          8
#define DT_LNK          10

struct kstat{//文件的属性内容
    uint64_t st_dev;
    uint64_t st_ino;
    uint32_t st_mode;
    uint32_t st_nlink;
    uint32_t st_uid;
    uint32_t st_gid;
    uint64_t st_rdev;
    uint64_t __pad;
    int64_t  st_size;
    uint32_t st_blksize;
    int32_t  __pad2;
    uint64_t st_blocks;
    int64_t  st_atime_sec;
    int64_t  st_atime_nsec;
    int64_t  st_mtime_sec;
    int64_t  st_mtime_nsec;
    int64_t  st_ctime_sec;
    int64_t  st_ctime_nsec;
    uint32_t __unused[2];
};
struct linux_dirent64{
    uint64_t d_ino;
    int64_t d_off;
    uint16_t d_reclen;
    uint8_t d_type;
    char d_name[];
};

typedef struct process process;
struct vfs_file;

enum vfs_file_type{
    VFS_TYPE_NONE=0,
    VFS_TYPE_CONSOLE,
    VFS_TYPE_FILE,
    VFS_TYPE_DIR,
    VFS_TYPE_PIPE,
};

struct vfs_file_ops{
    int64_t (*read)(struct vfs_file *vfile,void *buf,size_t len);
    int64_t (*write)(struct vfs_file *vfile,const void *buf,size_t len);
    int (*close)(struct vfs_file *vfile);
    int (*stat)(struct vfs_file *vfile,struct kstat *st);//获取属性
    int64_t (*getdents)(struct vfs_file *vfile,void *buf,size_t len);//获取目录项
};

typedef struct vfs_file{
    enum vfs_file_type type;
    int refcnt;
    uint32_t flags;
    uint64_t offset;
    char path[MAX_PATH];//文件path保存的总是绝对路径
    const struct vfs_file_ops *ops;
    void *priv;//私有数据
    int has_custom_atime;
    int64_t atime_sec;
    int64_t atime_nsec;
    int has_custom_mtime;
    int64_t mtime_sec;
    int64_t mtime_nsec;
} vfs_file;

int ext4_fill_kstat(const char *path,struct kstat *st);

//vfsfile类
vfs_file * vfs_file_alloc(enum vfs_file_type type,uint32_t flag,const struct vfs_file_ops *op,void *priv);
vfs_file * vfs_file_dup(vfs_file *vfile);
void vfs_file_close(vfs_file *vfile);

//文件描述符类
int vfs_fd_alloc(process *proc,vfs_file *vfile,int min_fd);
vfs_file * vfs_fd_get(process *proc,int fd);
int vfs_fd_close(process *proc,int fd);

//fdcwd初始化，forkdup,exit清除
void vfs_proc_fd_cwd_init(process *proc);
void vfs_proc_fork(process *father,process *child);
void vfs_proc_exit(process *proc);

int vfs_resolve_path(process *proc,int dirfd,const char *path,char *abs_path,size_t len);
int vfs_resolve_lib_fallback(const char *abs_path,char *out_path,size_t cap);
//串口类
vfs_file * vfs_console_create(uint32_t flag);


int ext4_vfs_open(const char *path,uint32_t flags,uint32_t mode,vfs_file **vfile);
int ext4_vfs_mkdir(const char *path,uint32_t mode);
int ext4_vfs_unlink(const char *path,uint32_t flag);
int ext4_vfs_is_dir(const char *path);
int ext4_vfs_read_whole_file(const char *path,uint8_t **out_buf,size_t *out_size);
int ext4_vfs_ftruncate(vfs_file *vfile,uint64_t length);
int ext4_vfs_utimens(const char *path,int set_atime,uint32_t atime,int set_mtime,uint32_t mtime);

int16_t pipe_poll_event(vfs_file *vfile,int16_t event);
int pipe_create(vfs_file **readvfile,vfs_file ** writevfile);

int pseudo_vfs_is_dir(const char *abs_path);
int pseudo_vfs_is_bin_applet(const char *abs_path);
int pseudo_vfs_stat(const char *abs_path,struct kstat *st);
int pseudo_vfs_open(const char *abs_path,uint32_t flags,vfs_file **out_file);
int pseudo_vfs_ioctl(vfs_file *vfile,uint64_t req,uint64_t arg);