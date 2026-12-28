| SPDX-License-Identifier: GPL-2.0-or-later
| void limit_peaks(const int32_t *x, int32_t peak[8]): the highest true peak of
| each 4 stereo frames, Q31. limit.c has the same in C and explains it.
| Runs between emac_begin() and emac_end().
        .text
        .globl  limit_peaks

        .macro  AGAINST v               | d3 = max(d3, |v|)
        tst.l   \v
        jpl     8f
        not.l   \v
8:      cmp.l   \v,%d3
        jge     9f
        move.l  \v,%d3
9:
        .endm

limit_peaks:
        lea     -44(%sp),%sp
        movem.l %d2-%d7/%a2-%a6,(%sp)

| A quarter and three quarters between two samples.
        lea     limit_quarter,%a0
        movem.l (%a0),%d6-%d7/%a1-%a6
        move.l  48(%sp),%a0
        moveq   #0,%d5                  | the group's offset in peak
1:      moveq   #0,%d3
        moveq   #8,%d4                  | 4 frames, 2 channels
2:      move.l  (%a0),%d0
        mac.l   %d0,%d6,%acc0
        mac.l   %d0,%a6,8(%a0),%d0,%acc1
        mac.l   %d0,%d7,%acc0
        mac.l   %d0,%a5,16(%a0),%d0,%acc1
        mac.l   %d0,%a1,%acc0
        mac.l   %d0,%a4,24(%a0),%d0,%acc1
        mac.l   %d0,%a2,%acc0
        mac.l   %d0,%a3,32(%a0),%d0,%acc1
        mac.l   %d0,%a3,%acc0
        mac.l   %d0,%a2,40(%a0),%d0,%acc1
        mac.l   %d0,%a4,%acc0
        mac.l   %d0,%a1,48(%a0),%d0,%acc1
        mac.l   %d0,%a5,%acc0
        mac.l   %d0,%d7,56(%a0),%d0,%acc1
        mac.l   %d0,%a6,%acc0
        mac.l   %d0,%d6,%acc1
        addq.l  #4,%a0
        movclr.l %acc0,%d1
        movclr.l %acc1,%d2
        AGAINST %d1
        AGAINST %d2
        subq.l  #1,%d4
        jne     2b
        move.l  %a0,%d1
        move.l  52(%sp),%a0
        move.l  %d3,(%a0,%d5.l)
        move.l  %d1,%a0
        addq.l  #4,%d5
        moveq   #32,%d0
        cmp.l   %d5,%d0
        jne     1b

| Halfway, and the samples themselves.
        lea     limit_half,%a0
        movem.l (%a0),%a1-%a4
        move.l  48(%sp),%a0
        move.l  52(%sp),%a5
        moveq   #8,%d5
1:      move.l  (%a5),%d3
        moveq   #8,%d4
2:      move.l  (%a0),%d0
        mac.l   %d0,%a1,8(%a0),%d0,%acc0
        mac.l   %d0,%a2,16(%a0),%d0,%acc0
        mac.l   %d0,%a3,24(%a0),%d0,%acc0
        move.l  %d0,%d2
        mac.l   %d0,%a4,32(%a0),%d0,%acc0
        mac.l   %d0,%a4,40(%a0),%d0,%acc0
        mac.l   %d0,%a3,48(%a0),%d0,%acc0
        mac.l   %d0,%a2,56(%a0),%d0,%acc0
        mac.l   %d0,%a1,%acc0
        addq.l  #4,%a0
        movclr.l %acc0,%d1
        AGAINST %d2
        AGAINST %d1
        subq.l  #1,%d4
        jne     2b
        move.l  %d3,(%a5)+
        subq.l  #1,%d5
        jne     1b

        movem.l (%sp),%d2-%d7/%a2-%a6
        lea     44(%sp),%sp
        rts
