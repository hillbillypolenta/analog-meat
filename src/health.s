| SPDX-License-Identifier: GPL-2.0-or-later
| Load meter for Analog Heat +FX OS 1.02, read over USB MIDI SysEx.
|
| A port of the measuring method and message format of DigiHealth
| (https://github.com/elekloader/digihealth), GPL-2.0-or-later.
|
| It only counts. Every number is a running total of DTIM0 ticks (the bus
| clock, which the OS itself takes as 132 MHz), so the PC works out the load
| from the difference between two readings. Nothing is drawn and nothing in the
| device can be changed over USB.
|
| Request:  F0 00 20 3C 7D 00  pack7(command, sequence, ...)  F7
| Reply:    F0 00 20 3C 7D 00  pack7(command|80, sequence, data)  F7
|   1 HELLO  -> "AHFX", version.w
|   2 STATS  -> the words from `now` to `stats_end`; clears the maxima
|   3 PEEK address.l length.w (1-240) -> address.l, bytes

        .equ    TIMER,     0xfc07000c   | DTIM0 count, free running
        .equ    TCB,       0x4160d0ac   | the running task
        .equ    IDLE_TCB,  0x40605dfc   | the main task: idles after start-up
        .equ    BLOCKS,    0x4160cce8   | audio blocks the DMA has delivered
        .equ    SEND,      0x4007351c   | bool (buf, len, abort *, port)
        .equ    HEADER,    0x40109c86   | F0 00 20 3C, as the stock router has it
        .equ    ISR_BACK,  0x400a3eee
        .equ    FX_BACK,   0x40017a9a
        .equ    MAXOUT,    256

        .text
        .globl  hook_switch, hook_in, hook_out, hook_fx, hook_sysex

| Context switch, interrupts off. a0 = the task coming in; a0, a1 and d1 must
| survive. Replaces `move.l #$ffffdfff,%d0`.
hook_switch:
        move.l  %d1,-(%sp)
        move.l  TIMER,%d1
        move.l  TCB,%d0
        cmp.l   #IDLE_TCB,%d0
        jne     1f
        move.l  %d1,%d0
        sub.l   last_switch,%d0
        add.l   %d0,idle
1:      move.l  %d1,last_switch
        addq.l  #1,switches
        move.l  (%sp)+,%d1
        move.l  #0xffffdfff,%d0
        rts

| Audio interrupt, first two instructions. Everything is saved after them.
hook_in:
        link.w  %fp,#-136
        movem.l %d0-%d7/%a0-%a5,(%sp)
        move.l  TIMER,%d0
        move.l  %d0,%d1
        sub.l   render_in,%d1           | time since the last one started
        move.l  %d0,render_in
        cmp.l   gap_max,%d1
        jls     1f
        move.l  %d1,gap_max
1:      jmp     ISR_BACK

| Audio interrupt, its last three instructions.
hook_out:
        move.l  TIMER,%d0
        sub.l   render_in,%d0
        add.l   %d0,render
        addq.l  #1,renders
        cmp.l   render_max,%d0
        jls     1f
        move.l  %d0,render_max
1:      move.l  TCB,%d1
        cmp.l   #IDLE_TCB,%d1
        jne     2f
        add.l   %d0,render_idle
2:      movem.l -136(%fp),%d0-%d7/%a0-%a5
        unlk    %fp
        rte

| Effect dispatcher, first two instructions. Only the audio interrupt calls it,
| so one saved return address is enough. d0, d1, a0 and a1 are free here.
hook_fx:
        move.l  (%sp),fx_ret
        move.l  4(%sp),%d0
        move.l  %d0,fx_id
        lea     fx_done(%pc),%a0
        move.l  %a0,(%sp)
        move.l  TIMER,%d0
        move.l  %d0,fx_in
        lea     -16(%sp),%sp
        moveq   #7,%d1
        jmp     FX_BACK
fx_done:
        move.l  TIMER,%d0
        sub.l   fx_in,%d0
        moveq   #7,%d1
        and.l   fx_id,%d1
        lea     fx_time,%a0
        add.l   %d0,(%a0,%d1.l*4)
        lea     fx_max,%a0
        cmp.l   (%a0,%d1.l*4),%d0
        jls     1f
        move.l  %d0,(%a0,%d1.l*4)
1:      move.l  fx_ret,%a0
        jmp     (%a0)

| SysEx router: a0 = d1 = message, d2 = length, d3 = port (2 or 4 = USB).
| Replaces `lea HEADER,%a2`. The router itself then drops our messages, since
| it has nothing for id 7D.
hook_sysex:
        lea     -20(%sp),%sp
        movem.l %d0-%d2/%a0-%a1,(%sp)
        moveq   #2,%d0
        cmp.l   %d0,%d3
        jeq     1f
        moveq   #4,%d0
        cmp.l   %d0,%d3
        jne     9f
1:      moveq   #10,%d0                 | header, two packed bytes, F7
        cmp.l   %d0,%d2
        jlt     9f
        moveq   #26,%d0                 | the longest request is 17 bytes
        cmp.l   %d0,%d2
        jgt     9f
        lea     tx,%a1
        moveq   #6,%d0
2:      move.b  (%a0)+,%d1
        cmp.b   (%a1)+,%d1
        jne     9f
        subq.l  #1,%d0
        jne     2b
        subq.l  #7,%d2                  | the body
        moveq   #-9,%d1
        cmp.b   (%a0,%d2.l),%d1         | F7
        jne     9f
        jsr     request(%pc)
9:      movem.l (%sp),%d0-%d2/%a0-%a1
        lea     20(%sp),%sp
        lea     HEADER,%a2
        rts

| a0 = packed body, d2 = its length
request:
        lea     -20(%sp),%sp
        movem.l %d2-%d5/%a2,(%sp)
| Unpack into rx: each group of up to 7 bytes follows a byte of their top bits,
| the first byte's in bit 6.
        lea     rx,%a1
        clr.l   (%a1)
        clr.l   4(%a1)
1:      tst.l   %d2
        jle     3f
        mvz.b   (%a0)+,%d3
        subq.l  #1,%d2
        moveq   #7,%d4
2:      tst.l   %d2
        jle     3f
        add.l   %d3,%d3
        move.l  %d3,%d0
        and.l   #0x80,%d0
        mvz.b   (%a0)+,%d1
        or.l    %d1,%d0
        move.b  %d0,(%a1)+
        subq.l  #1,%d2
        subq.l  #1,%d4
        jne     2b
        jra     1b
3:      sub.l   #rx,%a1                 | a1 = bytes received
        lea     rx,%a0
        lea     out,%a2
        mvz.b   (%a0)+,%d3              | command
        move.l  %d3,%d0
        or.l    #0x80,%d0
        move.b  %d0,(%a2)+
        move.b  (%a0)+,(%a2)+           | sequence
        moveq   #1,%d0
        cmp.l   %d0,%d3
        jeq     hello
        moveq   #2,%d0
        cmp.l   %d0,%d3
        jeq     stats
        moveq   #3,%d0
        cmp.l   %d0,%d3
        jne     done

| Only plain memory: reading a device register could disturb it.
        moveq   #8,%d0
        cmp.l   %a1,%d0
        jne     done
        move.l  (%a0)+,%d1
        mvz.w   (%a0),%d4
        jeq     done
        cmp.l   #240,%d4
        jgt     done
        move.l  %d1,%d0
        sub.l   #0x40000000,%d0
        cmp.l   #0x04000000-240,%d0
        jls     4f
        move.l  %d1,%d0
        sub.l   #0x80000000,%d0
        cmp.l   #0x00010000-240,%d0
        jhi     done
4:      move.l  %d1,(%a2)+
        move.l  %d1,%a0
5:      move.b  (%a0)+,(%a2)+
        subq.l  #1,%d4
        jne     5b
        jra     reply

hello:  move.l  #0x41484658,(%a2)+      | "AHFX"
        move.w  #1,(%a2)+
        jra     reply

stats:  lea     now,%a0
        moveq   #(stats_end-now)/4,%d4
        move.w  %sr,%d5
        move.w  #0x2700,%sr             | one consistent set
        move.l  TIMER,%d0
        move.l  %d0,(%a0)
        move.l  BLOCKS,%d0
        move.l  %d0,blocks
6:      move.l  (%a0)+,(%a2)+
        subq.l  #1,%d4
        jne     6b
        clr.l   render_max
        clr.l   gap_max
        lea     fx_max,%a0
        moveq   #8,%d4
7:      clr.l   (%a0)+
        subq.l  #1,%d4
        jne     7b
        move.w  %d5,%sr

| Pack out..a2 behind the header and send it.
reply:  lea     out,%a0
        lea     tx+6,%a1
        move.l  %a2,%d2
        sub.l   %a0,%d2                 | bytes left
1:      move.l  %a1,%a2                 | where the top bits go
        clr.b   (%a1)+
        moveq   #0,%d3                  | the top bits
        moveq   #6,%d4
2:      tst.l   %d2
        jeq     4f
        mvz.b   (%a0)+,%d0
        subq.l  #1,%d2
        bclr    #7,%d0
        jeq     3f
        bset    %d4,%d3
3:      move.b  %d0,(%a1)+
        subq.l  #1,%d4
        jge     2b
4:      move.b  %d3,(%a2)
        tst.l   %d2
        jne     1b
        move.b  #0xf7,(%a1)+
        pea     2.w                     | USB
        clr.l   -(%sp)
        sub.l   #tx,%a1
        move.l  %a1,-(%sp)
        pea     tx
        jsr     SEND
        lea     16(%sp),%sp
done:   movem.l (%sp),%d2-%d5/%a2
        lea     20(%sp),%sp
        rts

        .balign 16                      | data stays off the code's cache lines
last_switch: .long 0
render_in:   .long 0
fx_ret:      .long 0
fx_id:       .long 0
fx_in:       .long 0
| What STATS returns. healthlog.py has the same list.
now:         .long 0                    | time of this reading
blocks:      .long 0                    | audio blocks delivered
renders:     .long 0                    | audio blocks processed
render:      .long 0                    | time in the audio interrupt
render_max:  .long 0                    | longest since the last reading
idle:        .long 0                    | time in the idle task, with interrupts
render_idle: .long 0                    | of which the audio interrupt
gap_max:     .long 0                    | longest time between audio interrupts
switches:    .long 0                    | task switches
fx_time:     .space 32                  | time in each effect, by effect id
fx_max:      .space 32                  | longest since the last reading
stats_end:

rx:     .space  24
tx:     .byte   0xf0,0x00,0x20,0x3c,0x7d,0x00
        .space  (MAXOUT*8+6)/7+2
        .balign 4
out:    .space  MAXOUT
