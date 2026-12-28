/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The dynamic EQ's settings: shared by the audio part (dyn.c) and the page (dyn_ui.c). */
#ifndef DYN_H
#define DYN_H
#include <stdint.h>
#include "log2.h"

/* Parameter ids: slot 3's, chorus's in stock. */
enum { ID_DFREQ = 88, ID_DWIDTH, ID_DTHR, ID_DRANGE, ID_DSPEED };
#define DYN_FX 2                                /* the effect id of slot 3 */
#define DYN_FULL 0x7f00                         /* a knob's top value */
#define DYN_MID 0x4000                          /* RANGE's 0 dB; a width of 1 octave */
#define DYN_LOWEST 15                           /* FREQ: 30 Hz to 16 kHz, as places in */
#define DYN_HIGHEST 247                         /*   geq_tables.h */
#define DYN_THR_DB 60                           /* THR: this far below 0 dB, up to 0 */
#define DYN_RANGE_DB 12
#define DYN_SPEEDS 5

static inline int32_t dyn_clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
/* FREQ's place in the tables, Q8 */
static inline int32_t dyn_pos(int32_t v)
{
    return DYN_LOWEST * 256 + dyn_clamp(v, 0, DYN_FULL) * (DYN_HIGHEST - DYN_LOWEST) / 127;
}
/* WIDTH in octaves between the points of half the effect, as log2, Q16:
 * 1/4 to 4 octaves */
static inline int32_t dyn_octaves(int32_t v)
{
    v = dyn_clamp(v, 0, DYN_FULL) - DYN_MID;
    return v > 0 ? v * 1040 / 129 : v * 8;
}
/* THR and RANGE, log2 Q16. RANGE has a small dead zone at 0 dB: the OS glides
 * a parameter to its new value and may stop just short of it. */
static inline int32_t dyn_thr(int32_t v)
{
    return (dyn_clamp(v, 0, DYN_FULL) - DYN_FULL) * (DB(DYN_THR_DB) / 508) / 64;
}
static inline int32_t dyn_range(int32_t v)
{
    v = dyn_clamp(v, 0, DYN_FULL) - DYN_MID;
    return v < 16 && v > -16 ? 0 : v * (DB(DYN_RANGE_DB) / 64) / (v > 0 ? 252 : 256);
}

/* For the page: the highest level in the band since it last looked (log2, Q16,
 * against our 0 dB; the page sets it back to DYN_QUIET), and the band's gain
 * now (log2, Q16). */
#define DYN_QUIET DB(-90)
extern volatile int32_t dyn_level, dyn_gain;
#endif
