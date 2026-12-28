/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The width control's settings: shared by the audio part (width.c) and the page (width_ui.c). */
#ifndef WIDTH_H
#define WIDTH_H
#include <stdint.h>

/* Parameter ids: bass focus's in stock. */
enum { ID_MONO = 125, ID_MID, ID_HIGH, ID_SPLIT };
#define WIDTH_FX 7                              /* the effect id, bass focus's */
#define WIDTH_FULL 0x7f00                       /* a knob's top value: 200 % */
#define WIDTH_MID 0x4000                        /* 100 % */
enum { MONOS = 7, SPLITS = 6 };                 /* MONO: off first */

/* For the page: how alike left and right are now. both / all is 1 for mono, 0
 * for unrelated sides, -1 for opposite ones. */
extern volatile int32_t width_both, width_all;
#endif
