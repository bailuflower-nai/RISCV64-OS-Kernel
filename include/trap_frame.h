#pragma once

#define OFF_RA 0
#define OFF_GP 8
#define OFF_TP 16
#define OFF_T0 24
#define OFF_T1 32
#define OFF_T2 40
#define OFF_T3 48
#define OFF_T4 56
#define OFF_T5 64
#define OFF_T6 72
#define OFF_S0 80
#define OFF_S1 88
#define OFF_S2 96
#define OFF_S3 104
#define OFF_S4 112
#define OFF_S5 120
#define OFF_S6 128
#define OFF_S7 136
#define OFF_S8 144
#define OFF_S9 152
#define OFF_S10 160
#define OFF_S11 168
#define OFF_A0 176
#define OFF_A1 184
#define OFF_A2 192
#define OFF_A3 200
#define OFF_A4 208
#define OFF_A5 216
#define OFF_A6 224
#define OFF_A7 232
#define OFF_SP 240
#define OFF_SEPC 248
#define OFF_SSTATUS 256
#define OFF_SCAUSE 264
#define OFF_STVAL 272
#define OFF_KERNEL_TP 280
#define OFF_F0  288
#define OFF_F1  296
#define OFF_F2  304
#define OFF_F3  312
#define OFF_F4  320
#define OFF_F5  328
#define OFF_F6  336
#define OFF_F7  344
#define OFF_F8  352
#define OFF_F9  360
#define OFF_F10 368
#define OFF_F11 376
#define OFF_F12 384
#define OFF_F13 392
#define OFF_F14 400
#define OFF_F15 408
#define OFF_F16 416
#define OFF_F17 424
#define OFF_F18 432
#define OFF_F19 440
#define OFF_F20 448
#define OFF_F21 456
#define OFF_F22 464
#define OFF_F23 472
#define OFF_F24 480
#define OFF_F25 488
#define OFF_F26 496
#define OFF_F27 504
#define OFF_F28 512
#define OFF_F29 520
#define OFF_F30 528
#define OFF_F31 536
#define OFF_FCSR 544

// #define KERNEL_FRAME_SIZE 248

// #define KERNEL_FRAME_ALIGN 256

#define FRAME_ALIGN 560

#define FRAME_SIZE 560

#ifndef __ASSEMBLER__

#include "risc_type.h"

// typedef struct kernel_trap_frame{
//     uint64_t ra;
//     uint64_t gp;
//     uint64_t tp;
//     uint64_t t0,t1,t2,t3,t4,t5,t6;
//     uint64_t s0,s1,s2,s3,s4,s5,s6,s7,s8,s9,s10,s11;
//     uint64_t a0,a1,a2,a3,a4,a5,a6,a7;
//     uint64_t sp;
// }kernel_trap_frame;

typedef struct trap_frame{
    uint64_t ra;
    uint64_t gp;
    uint64_t tp;
    uint64_t t0,t1,t2,t3,t4,t5,t6;
    uint64_t s0,s1,s2,s3,s4,s5,s6,s7,s8,s9,s10,s11;
    uint64_t a0,a1,a2,a3,a4,a5,a6,a7;
    uint64_t sp;
    uint64_t sepc,sstatus,scause,stval;
    uint64_t kernel_tp;
    uint64_t f[32];
    uint64_t fcsr;
    uint64_t _pad;
}trap_frame;

// _Static_assert(offsetof(kernel_trap_frame,ra)==OFF_RA,"ra_offset_wrong");
// _Static_assert(offsetof(kernel_trap_frame,gp)==OFF_GP,"gp_offset_wrong");
// _Static_assert(offsetof(kernel_trap_frame,tp)==OFF_TP,"tp_offset_wrong");
// _Static_assert(offsetof(kernel_trap_frame,t0)==OFF_T0,"t0_offset_wrong");
// _Static_assert(offsetof(kernel_trap_frame,t6)==OFF_T6,"t6_offset_wrong");
// _Static_assert(offsetof(kernel_trap_frame,s0)==OFF_S0,"s0_offset_wrong");
// _Static_assert(offsetof(kernel_trap_frame,s11)==OFF_S11,"s11_offset_wrong");
// _Static_assert(offsetof(kernel_trap_frame,a0)==OFF_A0,"a0_offset_wrong");
// _Static_assert(offsetof(kernel_trap_frame,a7)==OFF_A7,"a7_offset_wrong");
// _Static_assert(offsetof(kernel_trap_frame,sp)==OFF_SP,"sp_offset_wrong");
// _Static_assert(sizeof(kernel_trap_frame)==KERNEL_FRAME_SIZE,"frame_size_wrong");

_Static_assert(offsetof(trap_frame,ra)==OFF_RA,"ra_offset_wrong");
_Static_assert(offsetof(trap_frame,gp)==OFF_GP,"gp_offset_wrong");
_Static_assert(offsetof(trap_frame,tp)==OFF_TP,"tp_offset_wrong");
_Static_assert(offsetof(trap_frame,t0)==OFF_T0,"t0_offset_wrong");
_Static_assert(offsetof(trap_frame,t6)==OFF_T6,"t6_offset_wrong");
_Static_assert(offsetof(trap_frame,s0)==OFF_S0,"s0_offset_wrong");
_Static_assert(offsetof(trap_frame,s11)==OFF_S11,"s11_offset_wrong");
_Static_assert(offsetof(trap_frame,a0)==OFF_A0,"a0_offset_wrong");
_Static_assert(offsetof(trap_frame,a7)==OFF_A7,"a7_offset_wrong");
_Static_assert(offsetof(trap_frame,sp)==OFF_SP,"sp_offset_wrong");
_Static_assert(offsetof(trap_frame,f[0])==OFF_F0,"f0_offset_wrong");
_Static_assert(offsetof(trap_frame,f[31])==OFF_F31,"f31_offset_wrong");
_Static_assert(offsetof(trap_frame,fcsr)==OFF_FCSR,"fcsr_offset_wrong");
_Static_assert(sizeof(trap_frame)==FRAME_SIZE,"frame_size_wrong");

void trap(trap_frame *cur_trap);

#endif