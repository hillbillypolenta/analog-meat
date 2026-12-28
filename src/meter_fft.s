| SPDX-License-Identifier: GPL-2.0-or-later
| void meter_twist(int32_t *a, const int32_t *w, int32_t count, int32_t stride)
|
| The FFT's inner loop: `count` butterflies between the complex numbers from a
| on and those from a + count on. w points to half of cos and -sin, Q31, and
| moves by `stride` bytes. meter.c has the same in C. Runs between emac_begin()
| and emac_end().
        .text
        .globl  meter_twist
meter_twist:
        lea     -32(%sp),%sp
        movem.l %d2-%d7/%a2-%a3,(%sp)
        move.l  36(%sp),%a0
        move.l  40(%sp),%a2
        move.l  44(%sp),%d7
        move.l  48(%sp),%a3
        move.l  %d7,%d0
        lsl.l   #3,%d0
        lea     (%a0,%d0.l),%a1
1:      move.l  (%a2),%d0               | cos / 2
        move.l  4(%a2),%d1              | -sin / 2
        move.l  (%a1),%d2
        move.l  4(%a1),%d3
        mac.l   %d0,%d2,%acc0
        mac.l   %d1,%d2,%acc1
        msac.l  %d1,%d3,%acc0
        mac.l   %d0,%d3,%acc1
        move.l  (%a0),%d4
        move.l  4(%a0),%d5
        asr.l   #1,%d4
        add.l   %a3,%a2
        asr.l   #1,%d5
        movclr.l %acc0,%d2
        movclr.l %acc1,%d3
        move.l  %d4,%d6
        add.l   %d2,%d6
        sub.l   %d2,%d4
        move.l  %d6,(%a0)+
        move.l  %d5,%d6
        add.l   %d3,%d6
        sub.l   %d3,%d5
        move.l  %d6,(%a0)+
        move.l  %d4,(%a1)+
        move.l  %d5,(%a1)+
        subq.l  #1,%d7
        jne     1b
        movem.l (%sp),%d2-%d7/%a2-%a3
        lea     32(%sp),%sp
        rts
        .section .note.GNU-stack,"",@progbits
