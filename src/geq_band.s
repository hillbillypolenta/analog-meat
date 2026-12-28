| SPDX-License-Identifier: GPL-2.0-or-later
| G-EQ's inner loop: one band over 32 stereo frames. geq.c has the same in C,
| for the tests on a PC.
|
| void geq_band(int32_t *audio, struct band *b, const int32_t *step)
|
| step: what m0, m1 and m2 grow by each frame, or 0 when they stand still.
| The two halves of the filter run side by side in acc0 and acc1, and the
| output in acc2, so that nothing waits for an accumulator. Fractional,
| saturating, rounding mode (emac_begin) is on.
        .equ    M0, 8
        .equ    A1, 20
        .equ    L1, 32                  | the left memory; the right is 8 on
        .equ    CEIL, 3 << 22           | the ceiling, before the final shift

        .text
        .globl  geq_band

        .macro  LOOP glide
1:      move.l  (%a0),%d4               | v
        move.l  %d4,%d2
        sub.l   %d1,%d2                 | u = v - l2
        mac.l   %a1,%d0,%acc0
        mac.l   %a2,%d0,%acc1
        mac.l   %a2,%d2,%acc0
        mac.l   %a3,%d2,%acc1
        .if     \glide
        add.l   (%a4),%d6
        add.l   4(%a4),%a5
        add.l   8(%a4),%a6
        .endif
        mac.l   %d6,%d4,%acc2
        movclr.l %acc0,%d2              | v1 = a1 l1 + a2 u
        movclr.l %acc1,%d3
        add.l   %d1,%d3                 | v2 = l2 + a2 l1 + a3 u
        mac.l   %a5,%d2,%acc2
        mac.l   %a6,%d3,%acc2
        neg.l   %d0
        neg.l   %d1
        add.l   %d2,%d0
        add.l   %d3,%d1
        add.l   %d2,%d0                 | l1 = 2 v1 - l1
        add.l   %d3,%d1                 | l2 = 2 v2 - l2
        movclr.l %acc2,%d5              | m0 v + m1 v1 + m2 v2
        move.l  %d5,%d4
        add.l   #CEIL,%d4
        cmp.l   #2*CEIL,%d4
        jhi     3f
2:      lsl.l   #3,%d5
        move.l  %d5,(%a0)
        addq.l  #8,%a0
        subq.l  #1,%d7
        jne     1b
        jra     4f
3:      tst.l   %d5
        smi     %d5
        extb.l  %d5                     | -1 below, 0 above
        eor.l   #CEIL,%d5
        jra     2b
4:
        .endm

| In: a0 = audio, d0/d1 = memory. One channel.
still:  moveq   #32,%d7
        LOOP    0
        rts
glide:  moveq   #32,%d7
        LOOP    1
        rts

geq_band:
        lea     -44(%sp),%sp
        movem.l %d2-%d7/%a2-%a6,(%sp)
        move.l  52(%sp),%a4
        movem.l A1(%a4),%a1-%a3
        movem.l L1(%a4),%d0-%d1
        tst.l   56(%sp)
        jne     1f

        move.l  M0(%a4),%d6
        move.l  M0+4(%a4),%a5
        move.l  M0+8(%a4),%a6
        move.l  48(%sp),%a0
        jsr     still(%pc)
        movem.l %d0-%d1,L1(%a4)
        movem.l L1+8(%a4),%d0-%d1
        move.l  48(%sp),%a0
        addq.l  #4,%a0
        jsr     still(%pc)
        jra     2f

1:      move.l  M0(%a4),%d6
        move.l  M0+4(%a4),%a5
        move.l  M0+8(%a4),%a6
        move.l  56(%sp),%a4
        move.l  48(%sp),%a0
        jsr     glide(%pc)
        move.l  52(%sp),%a4
        movem.l %d0-%d1,L1(%a4)
        movem.l L1+8(%a4),%d0-%d1
        move.l  M0(%a4),%d6
        move.l  M0+4(%a4),%a5
        move.l  M0+8(%a4),%a6
        move.l  56(%sp),%a4
        move.l  48(%sp),%a0
        addq.l  #4,%a0
        jsr     glide(%pc)
        move.l  52(%sp),%a4
2:      movem.l %d0-%d1,L1+8(%a4)
        movem.l (%sp),%d2-%d7/%a2-%a6
        lea     44(%sp),%sp
        rts
