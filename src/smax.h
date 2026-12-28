/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SONIC MAX's settings: shared by the audio part (smax.c) and the pages (smax_ui.c). */
#ifndef SMAX_H
#define SMAX_H
#include <stdint.h>

/* Parameter ids: slot 4's, delay's in stock. */
enum { ID_PRC = 93, ID_LOW, ID_OUT, ID_PHS, ID_XOV, ID_SPD, ID_SAT, ID_LEFT };
#define SMAX_FX 0                               /* the effect id of slot 4 */
#define SMAX_FULL 0x7f00                        /* a knob's top value */
#define SMAX_MID 0x4000                         /* OUT's 0 dB */

enum { CORNERS = 3, SPEEDS = 3 };

/* For the page, as they are now: the top's and the bottom's gain (log2, Q16;
 * 65536 is 6.02 dB) and the three bands' levels (Q28, 1.0 is 2^31). */
extern volatile int32_t smax_top, smax_bottom, smax_level[3];
#endif
