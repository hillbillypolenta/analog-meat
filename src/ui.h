/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the pages of our effects share. */
#ifndef UI_H
#define UI_H
#include <stdint.h>
#include "os102.h"

#define KNOBS 4
#define WORD(id) ((id) - 16)                    /* `params` holds parameter id n in word n - 16 */

/* ---- words */
char *cat(char *p, const char *s);
char *num(char *p, int32_t n);
char *tenths(char *p, int32_t n);               /* 153 -> "15.3", -7 -> "-0.7" */

/* ---- parameters. The text and drawing functions are called by the OS through
 * std::function: (storage, buffer, its size, value) and (storage, not used
 * here, value, screen, centre x, y). The buffer holds 32 characters. */
typedef void (*text_fn)(void *, char *, int32_t, int32_t);
typedef void (*draw_fn)(void *, int32_t, int32_t, void *, int32_t, int32_t);
struct param {
    uint8_t id, like, feel;                     /* whose knob's looks and whose steps it borrows */
    uint8_t bipolar, kind;                      /* kind 2: a list, and not a modulation target */
    uint16_t max, def;
    text_fn text;
    draw_fn draw;                               /* 0: the borrowed one */
    const char *name[3], *caps[2];              /* long, medium, short; LONG, SHORT */
};
void ui_params(const struct param *list, int32_t n, const char *effect, const char *shorter);
void ui_reset(void *kit, const struct param *list, int32_t n, int32_t fx);  /* a preset: defaults, off */
/* What modulates `params` words from..from+n-1 of a preset: to words `to`..., or nothing (-1). */
void ui_retarget(void *kit, int32_t from, int32_t n, int32_t to);
void ui_send(const struct param *list, int32_t n);          /* the defaults, to the audio side */

/* ---- clicks. clicks(id) says whether a click does something to a knob. */
int32_t ui_turn(page *p, event *e, int32_t (*clicks)(uint32_t));
/* Before os_page_key(): was this a click? Then value[0] is the knob's value
 * without the nudge. Do the click after os_page_key(), and call ui_clicked(). */
int32_t ui_click(page *p, event *e, int32_t (*clicks)(uint32_t), int32_t *value);
void ui_clicked(page *p, int32_t knob);
/* A page's whole key handler, when a click takes a list's next value: steps(id)
 * is how many a list has, 0 for other knobs. */
int32_t ui_next(page *p, event *e, int32_t (*steps)(uint32_t));
#endif
