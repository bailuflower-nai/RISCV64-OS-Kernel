.section .text.boot.entry
.globl boot
boot:
    mv s0, a0
    mv tp, a0
    mv s1, a1

    csrw sscratch, zero

    la sp, boot_stack_top

    call boot_init_pagetable

    la sp, _stack_top_pa
    ld t0, kernel_offset_val
    add sp, sp, t0

    la t1, _bss_pa
    la t2, _bss_end_pa
.Lbss_loop:
    bgeu t1, t2, .Lend
    sd zero, 0(t1)  
    addi t1, t1, 8
    j .Lbss_loop
.Lend:
    mv a2, a0
    mv a0, s0
    add a1, s1, t0

    ld t1, kmain_addr
    jr t1

.align 3

kernel_offset_val:
    .quad 0xffffffc000000000
kmain_addr:
    .quad kmain

.section .bss.boot

.align 12

boot_stack:
    .space 4096*4
boot_stack_top:
