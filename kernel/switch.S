#include "process_control_block.h"

.section .text.swtch
.balign 4
.globl swtch
swtch:
    mv t0, a0
    sd ra, CON_OFF_RA(t0)
    sd sp, CON_OFF_SP(t0)
    sd s0, CON_OFF_S0(t0)
    sd s1, CON_OFF_S1(t0)
    sd s2, CON_OFF_S2(t0)
    sd s3, CON_OFF_S3(t0)
    sd s4, CON_OFF_S4(t0)
    sd s5, CON_OFF_S5(t0)
    sd s6, CON_OFF_S6(t0)
    sd s7, CON_OFF_S7(t0)
    sd s8, CON_OFF_S8(t0)
    sd s9, CON_OFF_S9(t0)
    sd s10, CON_OFF_S10(t0)
    sd s11, CON_OFF_S11(t0)

    mv t0, a1
    ld ra, CON_OFF_RA(t0)
    ld sp, CON_OFF_SP(t0)
    ld s0, CON_OFF_S0(t0)
    ld s1, CON_OFF_S1(t0)
    ld s2, CON_OFF_S2(t0)
    ld s3, CON_OFF_S3(t0)
    ld s4, CON_OFF_S4(t0)
    ld s5, CON_OFF_S5(t0)
    ld s6, CON_OFF_S6(t0)
    ld s7, CON_OFF_S7(t0)
    ld s8, CON_OFF_S8(t0)
    ld s9, CON_OFF_S9(t0)
    ld s10, CON_OFF_S10(t0)
    ld s11, CON_OFF_S11(t0)

.Lreturn:
    
    ret
    