/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The meters: shared by the measuring part (meter.c) and the screens (meter_ui.c). */
#ifndef METER_H
#define METER_H
#include <stdint.h>

/* Levels are log2 of amplitude, Q16 (65536 is 6.02 dB), against the
 * outputs' full scale. Loudness is in the same units. */
#define METER_NONE (-(32 << 16))                /* nothing measured yet */
enum { METER_BANDS = 31, METER_HISTORY = 256 };

struct meter {
    int32_t momentary, shortterm, integrated;   /* 0.4 s, 3 s, gated since the last reset */
    int32_t range;                              /* loudness range since then, EBU Tech 3342 */
    int32_t loudest;                            /* highest true peak since then */
    int32_t both, left, right;                  /* for the correlation: both / sqrt(left right) */
    int32_t seconds;                            /* since the reset */
    int16_t history[METER_HISTORY];             /* short-term loudness once a second, Q8 */
    int32_t band[METER_BANDS];                  /* the spectrum, a third of an octave each */
    int32_t spectra;                            /* counts the spectra made */
    int32_t lost;                               /* blocks that came too fast to measure */
};
extern volatile struct meter meter;
extern volatile int32_t meter_spectrum;         /* the screen wants the spectrum */
extern volatile int32_t meter_reset;            /* start the integrated figures again */
#endif
