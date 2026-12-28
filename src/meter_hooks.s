| SPDX-License-Identifier: GPL-2.0-or-later
| Where the meters get in touch with the OS; build.py lists the places.

        .equ    TCB,        0x4160d0ac  | the running task
        .equ    IDLE_TCB,   0x40605dfc  | the main task: idles after start-up
        .equ    BOOT_FLAGS, 0x4019d0d4
        .equ    BOOT_MORE,  0x400a7e48
        .equ    TAP_NEXT,   0x400a479a

        .text
        .globl  meter_tap, meter_idle, meter_spin, meter_loop, meter_switch

| Audio interrupt, after the preset's VOLUME and OUTPUT GAIN: what goes to the
| outputs, full scale 2^31. a3 = the block, 32 stereo frames; d0 and a0 are
| free. Replaces two instructions. In analog mode the OS doesn't come by here.
meter_tap:
        lea     -40(%sp),%sp
        movem.l %d1-%d7/%a1-%a3,(%sp)
        move.l  meter_in,%d0
        moveq   #127,%d1
        and.l   %d0,%d1
        lsl.l   #8,%d1
        lea     meter_ring,%a1
        add.l   %d1,%a1
        .rept   8
        movem.l (%a3),%d0-%d7
        movem.l %d0-%d7,(%a1)
        lea     32(%a3),%a3
        lea     32(%a1),%a1
        .endr
        addq.l  #1,meter_in
        movem.l (%sp),%d1-%d7/%a1-%a3
        lea     40(%sp),%sp
        lea     36(%sp),%sp
        move.l  %d7,%d0
        jmp     TAP_NEXT

| The main task spins here once everything runs. Now it measures instead,
| whenever no other task wants the CPU.
meter_idle:
        moveq   #64,%d0
        and.l   BOOT_FLAGS,%d0
        jne     1f
        jmp     BOOT_MORE
1:
meter_spin:
        move.w  %sr,%d2                 | from here on, two sets of EMAC registers
        move.w  #0x2700,%sr
        lea     emac_bank,%a2
        jsr     emac_store
        moveq   #1,%d0
        move.l  %d0,emac_split
        move.w  %d2,%sr
meter_loop:
        jsr     meter_run
        jra     meter_loop

| Task switch, interrupts off, everything saved. a0 = the task coming in; a0,
| a1 and d1 must survive. The OS doesn't keep the EMAC's registers for each
| task, but other tasks compute with them too: so when the main task goes or
| comes, exchange them. Replaces `move.w %d1,0xfc080000`.
meter_switch:
        move.w  %d1,0xfc080000
        tst.l   emac_split
        jeq     2f
        move.l  #IDLE_TCB,%d0
        cmp.l   TCB,%d0
        jeq     1f
        cmp.l   %a0,%d0
        jne     2f
        jra     3f
1:      cmp.l   %a0,%d0                 | from itself to itself
        jeq     2f
3:      lea     emac_bank,%a2
        movem.l (%a2),%d2-%d7/%a3-%a4
        lea     -32(%sp),%sp
        movem.l %d2-%d7/%a3-%a4,(%sp)
        jsr     emac_store
        movem.l (%sp),%d2-%d7/%a3-%a4
        lea     32(%sp),%sp
        moveq   #0,%d0
        move.l  %d0,%macsr
        move.l  %d3,%acc0
        move.l  %d4,%acc1
        move.l  %d5,%acc2
        move.l  %d6,%acc3
        move.l  %d7,%accext01
        move.l  %a3,%accext23
        move.l  %a4,%mask
        move.l  %d2,%macsr
2:      rts

emac_store:                             | to (a2); uses d0
        move.l  %macsr,%d0
        move.l  %d0,(%a2)
        moveq   #0,%d0
        move.l  %d0,%macsr              | whole numbers: they come out as they are
        move.l  %acc0,%d0
        move.l  %d0,4(%a2)
        move.l  %acc1,%d0
        move.l  %d0,8(%a2)
        move.l  %acc2,%d0
        move.l  %d0,12(%a2)
        move.l  %acc3,%d0
        move.l  %d0,16(%a2)
        move.l  %accext01,%d0
        move.l  %d0,20(%a2)
        move.l  %accext23,%d0
        move.l  %d0,24(%a2)
        move.l  %mask,%d0
        move.l  %d0,28(%a2)
        move.l  (%a2),%d0
        move.l  %d0,%macsr
        rts

        .data
        .balign 4
emac_split: .long 0
emac_bank:  .fill 8, 4, 0
        .section .note.GNU-stack,"",@progbits
