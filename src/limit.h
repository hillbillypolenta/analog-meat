/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The limiter's settings: shared by the audio part (limit.c) and the page (limit_ui.c). */
#ifndef LIMIT_H
#define LIMIT_H
#include <stdint.h>

/* Parameter ids: slot 5's, the first half of reverb's in stock. */
enum { ID_GAIN = 101, ID_CEIL, ID_REL, ID_LOOK };
#define LIMIT_FX 1                              /* the effect id of slot 5 */
#define LIMIT_FULL 0x7f00                       /* a knob's top value */
enum { GAIN_DB = 12, CEIL_DB = 12 };            /* 0 to +12 dB; -12 to 0 dB */
enum { RELEASES = 6, LOOKS = 3 };               /* release: Auto first */

/* For the page: the most reduction since it last looked (log2, Q16; 65536 is
 * 6.02 dB). The page sets it back to 0. */
extern volatile int32_t limit_gr;
#endif
