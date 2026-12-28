/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The transient shaper's settings: shared by the audio part (trans.c) and the page (trans_ui.c). */
#ifndef TRANS_H
#define TRANS_H
#include <stdint.h>

/* Parameter ids: slot 1's, sample rate reduction's in stock. */
enum { ID_ATTACK = 84, ID_SUSTAIN, ID_LEVEL, ID_BLEND };
#define TRANS_FX 3                              /* the effect id of slot 1 */
#define TRANS_FULL 0x7f00                       /* a knob's top value */
#define TRANS_MID 0x4000                        /* the middle of ATTACK, SUSTAIN and LEVEL */

/* For the page: the most the shaper has turned the sound up and down since it
 * last looked, without LEVEL (log2, Q16; 65536 is 6.02 dB). The page sets them
 * back to 0. */
extern volatile int32_t trans_up, trans_down;
#endif
