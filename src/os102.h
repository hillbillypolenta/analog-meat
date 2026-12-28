/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What our C code calls and reads in Analog Heat +FX OS 1.02. The addresses
 * are explained in docs/os102.md. Screen y runs upwards. */
#ifndef OS102_H
#define OS102_H
#include <stdint.h>
#define FN(at, ret, ...) ((ret (*)(__VA_ARGS__))(at))

typedef struct page page;
typedef struct event event;
#define PAGE_IDS(p)    (*(uint32_t **)((char *)(p) + 124))      /* its four knobs' parameters */
#define PAGE_LINKS(p)  (*(uint32_t *)((char *)(p) + 136))       /* dashes between knobs */
#define EVENT_KEY(e)   (((const int32_t *)(e))[3])
#define EVENT_FLAGS(e) (((const int32_t *)(e))[4])
#define TURN_KNOB(e)   (((const int32_t *)(e))[3] - 3)          /* a turn's event: 0 to 3 */
#define TURN_STEPS(e)  (((int32_t *)(e))[4])
enum { KEY_MAIN = 3, KEY_NO = 6, KEY_YES = 7, KEY_KNOB1 = 12 };
enum { PRESS = 1, REPEAT = 8 };        /* EVENT_FLAGS: neither PRESS nor REPEAT is a release */

#define os_page_key    FN(0x40086810, int32_t, page *, event *)
#define os_page_turn   FN(0x40061d50, int32_t, page *, event *)
#define os_page_redraw FN(0x4006d9ea, void, page *)
#define os_page_show(p, id) \
    FN((*(uint32_t **)(p))[24], void, page *, int32_t, int32_t, int32_t)(p, id, -1, 0)  /* name and value on top */
#define os_knob_reset  FN(0x40066a6e, void, void *, int32_t)    /* page + 148, knob */
#define os_key_held    FN(0x40070768, int32_t, int32_t)
#define os_draw_busy   FN(0x400868ce, int8_t, page *, void *)   /* true: it drew the whole page */
#define os_draw_knobs  FN(0x400614fa, void, page *, void *)
#define os_draw_off    FN(0x40086918, void, page *, void *)     /* "switched off", if it is */
#define os_fill        FN(0x40067cf6, void, void *, int32_t, int32_t, int32_t, int32_t, int32_t)
#define os_text        FN(0x40068910, void, void *, void *, int32_t, int32_t, int32_t, const char *, ...)
#define OS_SMALL       ((void *)0x404e6b38)      /* a font 5 high */

/* Counts at the bus clock, 132 MHz; wraps after 32 s. */
#define TIMER          (*(volatile uint32_t *)0xfc07000c)
#define MS(n)          ((uint32_t)(n) * 132000)

/* The OS returns pointers in d0; m68k-linux-gnu-gcc would look in a0. */
#define os_kit()       ((void *)FN(0x40082a98, uint32_t, int32_t)(FN(0x400ce2ae, int32_t, void)()))
#define os_kit_data    ((void *)0x405f307c)      /* its contents: KIT_WORD and so on */
#define os_get         FN(0x400820b4, int32_t, void *, int32_t)
#define os_set         FN(0x40081f56, void, void *, int32_t, int32_t, int32_t, int32_t)
#define os_to_audio    FN(0x400a53b2, int32_t, int32_t, int32_t)        /* word of `params`, value */
#define os_string      FN(0x400f18d2, void, void *, const char *, void *)

/* A parameter's descriptor: 38 words. */
#define PARAM(id) ((uint32_t *)0x404d9db8 + 38 * (id))
enum { P_KIND = 6, P_MIN, P_MAX, P_DEFAULT, P_STEP, P_BIGSTEP, P_FLAGS, P_MODULATE = 16,
       P_NAMES = 18, P_TEXT = 30,
       P_VALID = 34 };      /* P_VALID: is this value in range? If not, the screen says ERR */
/* How a knob shows it: 21 words. Numbers, then std::functions that live forever. */
enum { K_DRAW = 9 };
#define KNOB(id)  ((uint32_t *)0x405f3558 + 21 * (id))

/* A preset in memory: word n of `params`, the effects' order, on/off bits. */
#define KIT_WORD(k, n) (((int16_t *)((char *)(k) + 36))[n])
#define KIT_ORDER(k)   ((int16_t *)((char *)(k) + 268))
#define WORD_ON 126                              /* where `params` has KIT_ON */
#define KIT_ON(k)      (*(uint16_t *)((char *)(k) + 288))
#endif
