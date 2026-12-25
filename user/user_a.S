.section .text
.globl _start

_start:
    # 在用户栈上开 16 字节缓冲区，顺手验证用户栈可写且彼此隔离
    addi sp, sp, -16

    li s0, 0            # 循环计数 i = 0（放 s0，验证切换不破坏寄存器）
    li s1, 5            # A 跑 5 轮：0 ~ 4

loop:
    # 在用户栈上拼出 "A: 0\n" ~ "A: 4\n" (共 5 字节)
    li t0, 'A'
    sb t0, 0(sp)
    li t0, ':'
    sb t0, 1(sp)
    li t0, ' '
    sb t0, 2(sp)
    addi t0, s0, '0'    # 数字转 ASCII
    sb t0, 3(sp)
    li t0, 10           # '\n'
    sb t0, 4(sp)

    # sys_write(1, sp, 5)
    li a7, 64
    li a0, 1
    mv a1, sp
    li a2, 5
    ecall

    # 删掉原本的 sys_yield，换成纯忙等（依赖机器性能，大概跑出几十毫秒即可）
    li t1, 10000000
delay:
    addi t1, t1, -1
    bnez t1, delay

    addi s0, s0, 1
    blt s0, s1, loop

    # 打印退出提示（验证 .rodata 映射）
    li a7, 64
    li a0, 1
    la a1, exit_msg
    li a2, 8
    ecall

    # 恢复栈并调用 sys_exit(0)
    addi sp, sp, 16
    li a7, 93
    li a0, 0
    ecall

halt:
    j halt

.section .rodata
exit_msg:
    .ascii "A exit!\n"