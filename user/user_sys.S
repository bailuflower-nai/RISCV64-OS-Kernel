.section .text

.macro SYSCALL name, num
.global \name
\name:
    li a7, \num
    ecall
    ret
.endm

SYSCALL sys_chdir, 49
SYSCALL sys_write, 64
SYSCALL sys_exit, 93
SYSCALL sys_sched_yield, 124
SYSCALL sys_getpid, 172
SYSCALL sys_getppid, 173
SYSCALL sys_brk, 214
SYSCALL sys_clone, 220
SYSCALL sys_wait4, 260
SYSCALL sys_execve, 221