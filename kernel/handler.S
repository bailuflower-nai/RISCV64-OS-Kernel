#include "trap_frame.h"

.section .text.handler
.balign 4
.globl trap_entry
.globl trap_return
.globl jump_to_trap_return
trap_entry:
    csrrw sp, sscratch, sp
    beqz sp, .L1
    j .L2
.L1:
    csrrw sp, sscratch, sp
    csrw sscratch, sp

.L2:
    addi sp, sp, -FRAME_ALIGN
    sd ra, OFF_RA(sp)
    sd gp, OFF_GP(sp)
    sd tp, OFF_TP(sp)
    ld tp, OFF_KERNEL_TP(sp)
    sd t0, OFF_T0(sp)
    sd t1, OFF_T1(sp)
    sd t2, OFF_T2(sp)
    sd t3, OFF_T3(sp)
    sd t4, OFF_T4(sp)
    sd t5, OFF_T5(sp)
    sd t6, OFF_T6(sp)
    sd s0, OFF_S0(sp)
    sd s1, OFF_S1(sp)
    sd s2, OFF_S2(sp)
    sd s3, OFF_S3(sp)
    sd s4, OFF_S4(sp)
    sd s5, OFF_S5(sp)
    sd s6, OFF_S6(sp)
    sd s7, OFF_S7(sp)
    sd s8, OFF_S8(sp)
    sd s9, OFF_S9(sp)
    sd s10, OFF_S10(sp)
    sd s11, OFF_S11(sp)
    sd a0, OFF_A0(sp)
    sd a1, OFF_A1(sp)
    sd a2, OFF_A2(sp)
    sd a3, OFF_A3(sp)
    sd a4, OFF_A4(sp)
    sd a5, OFF_A5(sp)
    sd a6, OFF_A6(sp)
    sd a7, OFF_A7(sp)
    csrr t0, sepc
    sd t0, OFF_SEPC(sp)
    csrr t0, sstatus
    sd t0, OFF_SSTATUS(sp)
    li t1, 0x6000
    and t1, t0, t1
    beqz t1, .Lskip_fpu_save
    fsd f0,  OFF_F0(sp)
    fsd f1,  OFF_F1(sp)
    fsd f2,  OFF_F2(sp)
    fsd f3,  OFF_F3(sp)
    fsd f4,  OFF_F4(sp)
    fsd f5,  OFF_F5(sp)
    fsd f6,  OFF_F6(sp)
    fsd f7,  OFF_F7(sp)
    fsd f8,  OFF_F8(sp)
    fsd f9,  OFF_F9(sp)
    fsd f10, OFF_F10(sp)
    fsd f11, OFF_F11(sp)
    fsd f12, OFF_F12(sp)
    fsd f13, OFF_F13(sp)
    fsd f14, OFF_F14(sp)
    fsd f15, OFF_F15(sp)
    fsd f16, OFF_F16(sp)
    fsd f17, OFF_F17(sp)
    fsd f18, OFF_F18(sp)
    fsd f19, OFF_F19(sp)
    fsd f20, OFF_F20(sp)
    fsd f21, OFF_F21(sp)
    fsd f22, OFF_F22(sp)
    fsd f23, OFF_F23(sp)
    fsd f24, OFF_F24(sp)
    fsd f25, OFF_F25(sp)
    fsd f26, OFF_F26(sp)
    fsd f27, OFF_F27(sp)
    fsd f28, OFF_F28(sp)
    fsd f29, OFF_F29(sp)
    fsd f30, OFF_F30(sp)
    fsd f31, OFF_F31(sp)
    frcsr t1
    sd t1, OFF_FCSR(sp)
.Lskip_fpu_save:
    csrr t0, scause
    sd t0, OFF_SCAUSE(sp)
    csrr t0, stval
    sd t0, OFF_STVAL(sp)
    csrrw t0, sscratch, zero
    sd t0, OFF_SP(sp)
    mv a0, sp

    call trap

    j trap_return

trap_return:
    sd tp, OFF_KERNEL_TP(sp)
    ld ra, OFF_RA(sp)
    ld gp, OFF_GP(sp)
    ld tp, OFF_TP(sp)
    ld t0, OFF_SEPC(sp)
    csrw sepc, t0
    ld t0, OFF_SCAUSE(sp)
    csrw scause, t0
    ld t0, OFF_STVAL(sp)
    csrw stval, t0
    ld t0, OFF_SSTATUS(sp)
    li t1, 0x6000
    and t1, t0, t1
    beqz t1, .Lskip_fpu_restore
    csrs sstatus, t1
    fld f0,  OFF_F0(sp)
    fld f1,  OFF_F1(sp)
    fld f2,  OFF_F2(sp)
    fld f3,  OFF_F3(sp)
    fld f4,  OFF_F4(sp)
    fld f5,  OFF_F5(sp)
    fld f6,  OFF_F6(sp)
    fld f7,  OFF_F7(sp)
    fld f8,  OFF_F8(sp)
    fld f9,  OFF_F9(sp)
    fld f10, OFF_F10(sp)
    fld f11, OFF_F11(sp)
    fld f12, OFF_F12(sp)
    fld f13, OFF_F13(sp)
    fld f14, OFF_F14(sp)
    fld f15, OFF_F15(sp)
    fld f16, OFF_F16(sp)
    fld f17, OFF_F17(sp)
    fld f18, OFF_F18(sp)
    fld f19, OFF_F19(sp)
    fld f20, OFF_F20(sp)
    fld f21, OFF_F21(sp)
    fld f22, OFF_F22(sp)
    fld f23, OFF_F23(sp)
    fld f24, OFF_F24(sp)
    fld f25, OFF_F25(sp)
    fld f26, OFF_F26(sp)
    fld f27, OFF_F27(sp)
    fld f28, OFF_F28(sp)
    fld f29, OFF_F29(sp)
    fld f30, OFF_F30(sp)
    fld f31, OFF_F31(sp)
    ld t1, OFF_FCSR(sp)
    fscsr t1
.Lskip_fpu_restore:
    csrw sstatus, t0

.LSPPjudge:
    andi t0, t0, 0x100
    bnez t0, .Lspp1
    addi t0, sp, FRAME_ALIGN
    csrw sscratch, t0

.Lspp1:
    ld t0, OFF_T0(sp)
    ld t1, OFF_T1(sp)
    ld t2, OFF_T2(sp)
    ld t3, OFF_T3(sp)
    ld t4, OFF_T4(sp)
    ld t5, OFF_T5(sp)
    ld t6, OFF_T6(sp)
    ld s0, OFF_S0(sp)
    ld s1, OFF_S1(sp)
    ld s2, OFF_S2(sp)
    ld s3, OFF_S3(sp)
    ld s4, OFF_S4(sp)
    ld s5, OFF_S5(sp)
    ld s6, OFF_S6(sp)
    ld s7, OFF_S7(sp)
    ld s8, OFF_S8(sp)
    ld s9, OFF_S9(sp)
    ld s10, OFF_S10(sp)
    ld s11, OFF_S11(sp)
    ld a0, OFF_A0(sp)
    ld a1, OFF_A1(sp)
    ld a2, OFF_A2(sp)
    ld a3, OFF_A3(sp)
    ld a4, OFF_A4(sp)
    ld a5, OFF_A5(sp)
    ld a6, OFF_A6(sp)
    ld a7, OFF_A7(sp)
    ld sp, OFF_SP(sp)

.Lreturn:
    sret
