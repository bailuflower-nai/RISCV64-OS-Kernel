#pragma once

#include "risc_type.h"
#include "trap_frame.h"

#define SYS_getcwd      17//
#define SYS_dup         23//
#define SYS_dup3        24//
#define SYS_mkdirat     34//
#define SYS_unlinkat    35//
#define SYS_chdir       49//
#define SYS_openat      56//
#define SYS_close       57//
#define SYS_pipe2       59//
#define SYS_getdents64  61//
#define SYS_read        63//
#define SYS_write       64//
#define SYS_fstat       80//
#define SYS_exit        93//
#define SYS_exit_group  94//
#define SYS_nanosleep   101//
#define SYS_sched_yield 124//
#define SYS_times       153//
#define SYS_uname       160//
#define SYS_gettimeofday 169//
#define SYS_getpid      172//
#define SYS_getppid     173//
#define SYS_brk         214//
#define SYS_clone       220//
#define SYS_execve      221//
#define SYS_wait4       260//
#define SYS_mmap        222//
#define SYS_munmap      215//
#define SYS_umount2 39
#define SYS_mount 40
#define SYS_set_tid_address 96
#define SYS_set_robust_list 99
#define SYS_getuid 174
#define SYS_geteuid 175
#define SYS_getgid 176
#define SYS_getegid 177
#define SYS_setgid 144
#define SYS_setuid 146
#define SYS_rt_sigaction 134
#define SYS_rt_sigprocmask 135
#define SYS_rt_sigreturn 139
#define SYS_mprotect 226
#define SYS_prlimit64 261
#define SYS_ioctl 29
#define SYS_syslog 116
#define SYS_getrandom 278
#define SYS_clock_gettime 113
#define SYS_clock_nanosleep 115
#define SYS_lseek 62
#define SYS_readv 65
#define SYS_writev 66
#define SYS_newfstatat 79
#define SYS_faccessat 48
#define SYS_renameat2 276
#define SYS_utimensat 88
#define SYS_readlinkat 78
#define SYS_statfs 43
#define SYS_sysinfo 179
#define SYS_fcntl 25
#define SYS_sendfile 71
#define SYS_ppoll 73
#define SYS_kill 129
#define SYS_fstatfs 44
#define SYS_ftruncate 46
#define SYS_pread64 67
#define SYS_pwrite64 68
#define SYS_rt_sigtimedwait 137
#define SYS_setsid 157
#define SYS_gettid 178
#define SYS_madvise 233

#define SIGKILL 9
#define SIGCHLD 17
#define SIGSTOP 19
#define SIG_BLOCK 0
#define SIG_UNBLOCK 1
#define SIG_SETMASK 2

#define UTIME_NOW  0x3fffffffUL
#define UTIME_OMIT 0x3ffffffeUL

#define F_DUPFD         0
#define F_GETFD         1
#define F_SETFD         2
#define F_GETFL         3
#define F_SETFL         4
#define F_DUPFD_CLOEXEC 1030

#define POLLIN   0x0001
#define POLLOUT  0x0004
#define POLLERR  0x0008
#define POLLHUP  0x0010
#define POLLNVAL 0x0020

struct pollfd{
    int fd;  
    int16_t events; 
    int16_t revents;  
};

#define TCGETS 0x5401
#define TCSETS 0x5402
#define TCSETSW 0x5403
#define TCSETSF 0x5404
#define TIOCGPGRP 0x540f
#define TIOCSPGRP 0x5410
#define TIOCGWINSZ 0x5413
#define RTC_RD_TIME 0x80247009UL

struct linux_rtc_time{
    int tm_sec;
    int tm_min;
    int tm_hour;
    int tm_mday;
    int tm_mon;
    int tm_year;
    int tm_wday;
    int tm_yday;
    int tm_isdst;
};

#define RLIMIT_STACK 3
#define RLIMIT_NOFILE 7
#define RLIM64_INFINITY (~0UL)

#define AT_NULL   0
#define AT_PHDR   3
#define AT_PHENT  4
#define AT_PHNUM  5
#define AT_PAGESZ 6
#define AT_BASE   7
#define AT_ENTRY  9
#define AT_UID    11
#define AT_EUID   12
#define AT_GID    13
#define AT_EGID   14
#define AT_SECURE 23
#define AT_RANDOM 25

struct winsize{
    uint16_t ws_row;
    uint16_t ws_col;
    uint16_t ws_xpixel;
    uint16_t ws_ypixel;
};

struct rlimit64{
    uint64_t rlim_cur;
    uint64_t rlim_max;
};

struct iovec{
    uint64_t iov_base;
    size_t iov_len;
};

struct linux_statfs{
    int64_t  f_type;
    int64_t  f_bsize;
    uint64_t f_blocks;
    uint64_t f_bfree;
    uint64_t f_bavail;
    uint64_t f_files;
    uint64_t f_ffree;
    int32_t  f_fsid[2];
    int64_t  f_namelen;
    int64_t  f_frsize;
    int64_t  f_flags;
    int64_t  f_spare[4];
};

struct linux_sysinfo{
    int64_t  uptime;
    uint64_t loads[3];
    uint64_t totalram;
    uint64_t freeram;
    uint64_t sharedram;
    uint64_t bufferram;
    uint64_t totalswap;
    uint64_t freeswap;
    uint16_t procs;
    uint16_t pad;
    uint32_t pad2;
    uint64_t totalhigh;
    uint64_t freehigh;
    uint32_t mem_unit;
    uint32_t _f_pad;
};

_Static_assert(sizeof(struct linux_statfs) == 120, "linux_statfs size mismatch");
_Static_assert(sizeof(struct linux_sysinfo) == 112, "linux_sysinfo size mismatch");

int64_t copy_from_user(uint64_t pagetable,void * dst,uint64_t src_user,size_t len);
int64_t copy_to_user(uint64_t pagetable,uint64_t dst,const void *src,size_t len);
int64_t copy_str_from_user(uint64_t pagetable,void *dst,uint64_t src_user,size_t max_len);
void sys_call(uint64_t sys_function,trap_frame *cur_trap,uint64_t sepc,uint64_t stval);
void fill_random_bytes(uint8_t *buf,size_t len);
int64_t execve_block(uint64_t path_ptr,uint64_t argv_ptr,uint64_t envp_ptr,trap_frame *cur_trap);
