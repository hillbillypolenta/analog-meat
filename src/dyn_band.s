| SPDX-License-Identifier: GPL-2.0-or-later
| The dynamic EQ's inner loop: 8 stereo frames. dyn.c has the same in C, for the
| tests on a PC. The filter runs as in geq_band.s.
|
| void dyn_group(int32_t *audio, struct dyn_band *b, int32_t mul, int32_t step)
|
| Runs the filter, notes the band's highest peak in b->peak and, unless mul and
| step are both 0, adds mul times the band; mul grows by step each frame.
| Fractional, saturating, rounding mode (emac_begin) is on.
        .equ    A1, 0
        .equ    L1, 12                  | the left memory; the right is 8 on
        .equ    PEAK, 28
        .equ    CEIL, 1 << 28

        .text
        .globl  dyn_group

        .macro  LOOP change
        moveq   #8,%d7
1:      move.l  (%a0),%d4               | x
        move.l  %d4,%d2
        asr.l   #6,%d2
        sub.l   %d1,%d2                 | u = x / 64 - l2
        mac.l   %a1,%d0,%acc0
        mac.l   %a2,%d0,%acc1
        mac.l   %a2,%d2,%acc0
        mac.l   %a3,%d2,%acc1
        neg.l   %d0
        .if     \change
        asr.l   #3,%d4
        add.l   %a6,%a5
        .endif
        movclr.l %acc0,%d2              | v1 = a1 l1 + a2 u
        movclr.l %acc1,%d3              | a2 l1 + a3 u
        add.l   %d2,%d0
        add.l   %d3,%d1
        add.l   %d2,%d0                 | l1 = 2 v1 - l1
        add.l   %d3,%d1                 | l2 += 2 (a2 l1 + a3 u)
        lsl.l   #2,%d2
        .if     \change
        mac.l   %a5,%d2,%acc2
        .endif
        tst.l   %d2
        jpl     2f
        neg.l   %d2
2:      cmp.l   %d2,%d6
        jge     3f
        move.l  %d2,%d6
3:
        .if     \change
        movclr.l %acc2,%d5
        lsl.l   #5,%d5
        add.l   %d4,%d5                 | x / 8 + mul band / 8
        move.l  %d5,%d4
        add.l   #CEIL,%d4
        cmp.l   #2*CEIL-1,%d4
        jhi     5f
4:      lsl.l   #3,%d5
        move.l  %d5,(%a0)
        .endif
        addq.l  #8,%a0
        subq.l  #1,%d7
        jne     1b
        .if     \change
        rts
5:      tst.l   %d5
        smi     %d5
        extb.l  %d5                     | -1 below, 0 above
        eor.l   #CEIL-1,%d5
        jra     4b
        .else
        rts
        .endif
        .endm

listen: LOOP    0
change: LOOP    1

dyn_group:
        lea     -44(%sp),%sp
        movem.l %d2-%d7/%a2-%a6,(%sp)
        move.l  52(%sp),%a4
        move.l  48(%sp),%a0
        move.l  56(%sp),%a5
        move.l  60(%sp),%a6
        movem.l A1(%a4),%a1-%a3
        movem.l L1(%a4),%d0-%d1
        move.l  PEAK(%a4),%d6
        move.l  %a5,%d2
        or.l    60(%sp),%d2
        jne     1f
        jsr     listen(%pc)
        movem.l %d0-%d1,L1(%a4)
        movem.l L1+8(%a4),%d0-%d1
        move.l  48(%sp),%a0
        addq.l  #4,%a0
        jsr     listen(%pc)
        jra     2f
1:      jsr     change(%pc)
        movem.l %d0-%d1,L1(%a4)
        movem.l L1+8(%a4),%d0-%d1
        move.l  48(%sp),%a0
        addq.l  #4,%a0
        move.l  56(%sp),%a5
        jsr     change(%pc)
2:      movem.l %d0-%d1,L1+8(%a4)
        move.l  %d6,PEAK(%a4)
        movem.l (%sp),%d2-%d7/%a2-%a6
        lea     44(%sp),%sp
        rts
        .section .note.GNU-stack,"",@progbits
