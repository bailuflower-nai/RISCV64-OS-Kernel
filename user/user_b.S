.section .text
.globl _start

_start:
    addi sp, sp, -16

    li s0, 0            # 循环计数 i = 0
    li s1, 7            # B 跑 7 轮：0 ~ 6（比 A 多跑 2 轮）

loop:
    # 在用户栈上拼出 "B: 0\n" ~ "B: 6\n" (共 5 字节)
    li t0, 'B'
    sb t0, 0(sp)
    li t0, ':'
    sb t0, 1(sp)
    li t0, ' '
    sb t0, 2(sp)
    addi t0, s0, '0'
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

    # 打印退出提示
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
    .ascii "B exit!\n"