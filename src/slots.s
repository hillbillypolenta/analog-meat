| SPDX-License-Identifier: GPL-2.0-or-later
| Empty-slot scaffold for Analog Heat +FX OS 1.02.
|
| The audio interrupt calls the effect dispatcher once per effect and 32-frame
| block. Its table entries for the five removed effects point at slot_entry,
| which calls whatever slot_table holds for that effect id, or returns at once
| when the slot is empty.
|
| An effect is an ordinary C-style function:
|     void fx(int16_t *params, int32_t audio[32][2], int enabled);
| It must keep d2-d7/a2-a6 and leave macsr as it found it (0x20, fractional).
| `params` is the live parameter block; build.py lists each slot's words in it.

        .equ    DISPATCH_RET, 0x40017c5a  | restores d2/a2-a4 and returns
        .equ    BOOT_NEXT,    0x4009fbb6  | what the main task called here
        .equ    PARAM_INFO,   0x404d9db8  | parameter descriptors, 152 bytes each
        .equ    PARAM_SIZE,   152
        .equ    PARAM_FLAGS,  64          | five "can be modulated" bytes

        .text
        .globl  slot_entry, slot_table, boot_hook
        .globl  s_slot1, s_slot2, s_slot3, s_slot4, s_slot5
        .globl  s_long1, s_long2, s_long3, s_long4, s_long5
        .globl  p1, p2, p3, p4a, p4b, p5a, p5b, p2b

| In: the dispatcher's frame. 20(sp) = effect id, a2 = params, a3 = audio,
| d2.b = enabled.
slot_entry:
        move.l  20(%sp),%d0
        lea     slot_table(%pc),%a0
        move.l  (%a0,%d0.l*4),%d0
        jeq     1f
        move.l  %d0,%a0
        mvz.b   %d2,%d1
        move.l  %d1,-(%sp)
        move.l  %a3,-(%sp)
        move.l  %a2,-(%sp)
        jsr     (%a0)
        lea     12(%sp),%sp
1:      jmp     DISPATCH_RET

        .balign 4
| By effect id: 0, 1, 2, 3, (4 analog), 5 (GLUE; the stock compressor without
| EFFECTS), 6, 7 (width; only with EFFECTS, else bass focus runs as in stock).
slot_table:
        .long   SLOT_ID0, SLOT_ID1, SLOT_ID2, SLOT_ID3, 0, SLOT_ID5, SLOT_ID6, SLOT_ID7

| Runs once, early in the main task. Clears the modulation flags of the removed
| effects' parameters, so they are not offered as LFO/envelope/matrix targets.
boot_hook:
        .ifdef  EFFECTS
        jsr     trans_init              | these two before the limiter's
        jsr     dyn_init
        jsr     geq_init
        jsr     glue_init
        jsr     smax_init
        jsr     limit_init
        jsr     width_init              | last: the others borrow from bass focus
        .endif
        lea     hidden(%pc),%a0
1:      mvz.b   (%a0)+,%d0              | first id, 0 ends the list
        jeq     3f
        mvz.b   (%a0)+,%d1              | how many
        mulu.w  #PARAM_SIZE,%d0
        add.l   #PARAM_INFO+PARAM_FLAGS,%d0
        move.l  %d0,%a1
2:      clr.l   (%a1)
        clr.b   4(%a1)
        lea     PARAM_SIZE(%a1),%a1
        subq.l  #1,%d1
        jne     2b
        jra     1b
3:      jmp     BOOT_NEXT

        .ifdef  EFFECTS
hidden: .byte   100, 1                  | delay's one that SONIC MAX leaves
        .byte   114, 1                  | the compressor's one that GLUE leaves
        .byte   0                       | (the shaper has 84-87; the dynamic EQ 88-92; SONIC MAX 93-99; the limiter 101-104; G-EQ 105-108 and 117-124; GLUE 109-116; width 125-128)
        .else
hidden: .byte   84, 25                  | bits, chorus, delay, reverb: 84-108
        .byte   117, 8                  | warble: 117-124
        .byte   0
        .endif

        .ifdef  EFFECTS
s_slot1: .asciz "TRAN"
s_long1: .asciz "TRANSIENTS"
p1:     .asciz  "FX > TRANSIENTS"
s_slot2: .asciz "GEQ"
s_long2: .asciz "G-EQ"
p2:     .asciz  "FX > G-EQ 1/2"
p2b:    .asciz  "FX > G-EQ 2/2"
s_slot3: .asciz "DYN"
s_long3: .asciz "DYNAMIC EQ"
p3:     .asciz  "FX > DYNAMIC EQ"
s_glue: .asciz  "GLUE"
p6a:    .asciz  "FX > GLUE 1/2"
p6b:    .asciz  "FX > GLUE 2/2"
        .globl  s_glue, p6a, p6b
s_slot4: .asciz "SMAX"
s_long4: .asciz "SONIC MAX"
p4a:    .asciz  "FX > SONICMAX 1/2"
p4b:    .asciz  "FX > SONICMAX 2/2"
s_width: .asciz "WIDE"
s_long7: .asciz "WIDTH"
p7:     .asciz  "FX > WIDTH"
        .globl  s_width, s_long7, p7
s_slot5: .asciz "LIM"
s_long5: .asciz "LIMITER"
p5a:                                    | the second page is made, but not listed
p5b:    .asciz  "FX > LIMITER"
        .else
s_slot1: .asciz "SLT1"
s_long1: .asciz "SLOT 1"
p1:     .asciz  "FX > SLOT 1"
s_slot2: .asciz "SLT2"
s_long2: .asciz "SLOT 2"
p2:     .asciz  "FX > SLOT 2 1/2"
p2b:    .asciz  "FX > SLOT 2 2/2"
s_slot3: .asciz "SLT3"
s_long3: .asciz "SLOT 3"
p3:     .asciz  "FX > SLOT 3"
s_slot4: .asciz "SLT4"
s_long4: .asciz "SLOT 4"
p4a:    .asciz  "FX > SLOT 4 1/2"
p4b:    .asciz  "FX > SLOT 4 2/2"
s_slot5: .asciz "SLT5"
s_long5: .asciz "SLOT 5"
p5a:    .asciz  "FX > SLOT 5 1/2"
p5b:    .asciz  "FX > SLOT 5 2/2"
        .endif
        .balign 4

        .ifdef  EFFECTS
| ---- the guard for old presets ----
| A preset stores no sign of which effects it was made with, so an old one
| would hand sample rate reduction's settings to the transient shaper,
| chorus's to the dynamic EQ, warble's and reverb's to G-EQ, the stock compressor's
| to GLUE, delay's to SONIC MAX, the rest of reverb's to the limiter and bass
| focus's to the width control. Two
| bytes of the stored
| form (48 and 49 of its 304) are never written by the OS: the preset's name
| ends before them. We put a mark there when a preset is stored, and when one
| without it is read, the new effects' settings are replaced by harmless ones.
| Stock OS ignores the mark. One bit per effect we add: a preset made with an
| earlier build of ours keeps what that build had. Builds before the transient
| shaper wrote 0xa5c0 and six bits; now it is 0xa600 and eight. Those builds
| take a preset with the new mark for one without any.
        .globl  kit_read, kit_store
        .equ    READ_NEXT,  0x40041f1e  | the reader, after what we replaced
        .equ    MARK,       0xa600
        .equ    MARK_OLD,   0xa5c0
        .equ    MARK_GEQ,   1
        .equ    MARK_TRIAL, 2           | GLUE in slot 4, as in the trial builds
        .equ    MARK_GLUE,  4           | GLUE in the compressor's place
        .equ    MARK_SMAX,  8
        .equ    MARK_LIMIT, 16
        .equ    MARK_WIDTH, 32
        .equ    MARK_TRANS, 64
        .equ    MARK_DYN,   128         | the last one

| int read(kit, stored): 0 = fine
kit_read:
        moveq   #0,%d0
        move.l  8(%sp),%a0
        moveq   #6,%d1
        cmp.l   8(%a0),%d1              | older versions have no room for a mark
        jne     1f
        move.w  48(%a0),%d0
1:      move.l  %d0,-(%sp)
        move.l  12(%sp),-(%sp)
        move.l  12(%sp),-(%sp)
        jsr     read_stock
        addq.l  #8,%sp
        tst.l   %d0
        jne     3f
        move.l  (%sp),%d1
        and.l   #0xff00,%d1
        cmp.l   #MARK,%d1
        jeq     2f
        move.l  (%sp),%d1
        eor.l   #MARK_OLD,%d1           | leaves the old mark's six bits
        moveq   #63,%d0
        cmp.l   %d1,%d0
        jcc     1f
        moveq   #0,%d1                  | no mark: none of our effects
1:      move.l  %d1,(%sp)
2:      move.l  8(%sp),-(%sp)           | the kit
        btst    #0,7(%sp)               | MARK_GEQ
        jne     4f
        jsr     geq_defaults
4:      btst    #2,7(%sp)               | MARK_GLUE
        jne     5f
        btst    #1,7(%sp)               | MARK_TRIAL
        jne     6f
        jsr     glue_defaults
        jra     5f
6:      jsr     glue_move
5:      btst    #3,7(%sp)               | MARK_SMAX
        jne     7f
        jsr     smax_defaults
7:      btst    #4,7(%sp)               | MARK_LIMIT
        jne     8f
        jsr     limit_defaults
8:      btst    #5,7(%sp)               | MARK_WIDTH
        jne     9f
        jsr     width_defaults
9:      btst    #6,7(%sp)               | MARK_TRANS
        jne     10f
        jsr     trans_defaults
10:     btst    #7,7(%sp)               | MARK_DYN
        jne     11f
        jsr     dyn_defaults
11:     addq.l  #4,%sp
        moveq   #0,%d0
3:      addq.l  #4,%sp
        rts
read_stock:
        lea     -12(%sp),%sp
        movem.l %d2-%d4,(%sp)
        jmp     READ_NEXT

| The last copy of the routine that writes the stored form: a2 = stored + 16.
kit_store:
        move.w  290(%a3),286(%a2)
        move.w  #MARK+MARK_GEQ+MARK_GLUE+MARK_SMAX+MARK_LIMIT+MARK_WIDTH+MARK_TRANS+MARK_DYN,32(%a2)
        rts

| A MIDI CC sets half of a value and keeps the other half (d0, new half in d3,
| d5 = parameter id). On a knob between two steps, CC 127 then came out just
| above the top, and the OS dropped it. Our knobs stop at the top instead.
| Called over `or.l d3,d0` and the pushes of d0 and d5.
        .equ    FIRST_ID, 84
        .equ    LAST_ID,  128
        .equ    KNOB_TOP, 0x7f00
        .globl  cc_value
cc_value:
        move.l  (%sp)+,%a0
        or.l    %d3,%d0
        cmp.l   #KNOB_TOP,%d0
        jls     1f
        move.l  %d5,%d1
        sub.l   #FIRST_ID,%d1
        cmp.l   #LAST_ID-FIRST_ID,%d1
        jhi     1f
        move.l  #KNOB_TOP,%d0
1:      move.l  %d0,-(%sp)
        move.l  %d5,-(%sp)
        jmp     (%a0)
        .balign 4
        .endif

        .ifdef  TEST_EFFECT
| Test only: a fixed -6 dB trim, to prove that a slot really processes audio.
        .section .fx,"ax"
        .globl  test_trim
test_trim:
        tst.l   12(%sp)
        jeq     2f
        move.l  8(%sp),%a0
        moveq   #64,%d0
1:      move.l  (%a0),%d1
        asr.l   #1,%d1
        move.l  %d1,(%a0)+
        subq.l  #1,%d0
        jne     1b
2:      rts
        .balign 4
        .text
        .endif
