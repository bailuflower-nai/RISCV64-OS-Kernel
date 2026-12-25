#pragma once

#include <stdint.h>
#include <stddef.h>

#define SIGCHLD 17
#define WNOHANG 1
#define WEXITSTATUS(s) (((s)>>8) & 0xff)

int sys_chdir(const char *path);
long sys_write(int fd,const void *buf,size_t count);
void sys_exit(int code) __attribute__((noreturn));
long sys_sched_yield(void);
int sys_getpid(void);
int sys_getppid(void);
uint64_t sys_brk(uint64_t addr);
int sys_clone(unsigned long flags,void *stack,int *ptid,unsigned long tls,int *ctid);
int sys_wait4(int pid,int *wstatus,int options,void *rusage);
int sys_execve(const char *path,char *const argv[],char *const envp[]);

static inline int fork(void){
    return sys_clone(SIGCHLD,NULL,NULL,0,NULL);
}

static inline int wait(int *wstatus){
    return sys_wait4(-1,wstatus,0,NULL);
}
