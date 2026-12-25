.section .rodata
.align 4
.globl user_hello_start
.globl user_hello_end
.globl user_a_start
.globl user_a_end
.globl user_b_start
.globl user_b_end
.global _initproc_start, _initproc_end
.global _hello_exec_start, _hello_exec_end
.align 4
_initproc_start:
    .incbin "build/user/initproc.elf"
_initproc_end:

.align 4
user_hello_start:
    .incbin "user/user_hello.elf"
user_hello_end:

.align 4
user_a_start:
    .incbin "user/user_a.elf"
user_a_end:

.align 4
user_b_start:
    .incbin "user/user_b.elf"
user_b_end:

.align 4
_hello_exec_start:
    .incbin "build/user/hello_exec.elf"
_hello_exec_end: