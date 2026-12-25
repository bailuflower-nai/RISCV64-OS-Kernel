.section .text
.globl _start

_start:
    li a7, 64           
    li a0, 1           
    la a1, msg         
    li a2, 13         
    ecall          

loop:
    j loop

.section .rodata
msg:
    .ascii "Hello World!\n"