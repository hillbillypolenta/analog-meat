/* SPDX-License-Identifier: GPL-2.0-or-later */
/* G-EQ's settings: shared by the audio part (geq.c) and the pages (geq_ui.c). */
#ifndef GEQ_H
#define GEQ_H
#include <stdint.h>

enum { LF, LMF, HMF, HF, BANDS };
enum { SHELF, BELL, HIGHPASS };                 /* HIGHPASS: the low band only */

/* Parameter ids; `params` holds id n in word n - 16. */
#define ID_GAIN  117                            /* 117-120: LF LMF HMF HF */
#define ID_FREQ  121                            /* 121-124: likewise */
#define ID_LTYPE 105
#define ID_LMQ   106
#define ID_HMQ   107
#define ID_HTYPE 108
#ifndef WORD
#define WORD(id) ((id) - 16)
#endif

#define FULL 0x7f00                             /* a knob's top value */
#define MID  0x4000                             /* a gain knob's 0 dB */

/* Each band's range, as table positions: 30-450, 200-2.5k, 600-7k, 1.5k-16k Hz */
static const uint8_t f_lo[BANDS] = { 15, 85, 126, 159 };
static const uint8_t f_hi[BANDS] = { 115, 178, 216, 247 };

static inline int32_t clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
/* the frequency's place in the tables, Q8 */
static inline int32_t freq_pos(int32_t band, int32_t v)
{
    return f_lo[band] * 256 + clamp(v, 0, FULL) * (f_hi[band] - f_lo[band]) / 127;
}
#endif
