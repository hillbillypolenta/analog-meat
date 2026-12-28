/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Stereo width in three bands for the Analog Heat +FX, the audio part. Written
 * for this project; the idea of a width for each of three bands is after the
 * Endorphin.es Golden Master.
 *
 * Only the side signal, (left - right) / 2, is ever changed. So the mono sum
 * always stays as it was, and nothing is delayed or smeared. Below MONO a
 * 12 dB/octave filter takes the side away; what is left is split in two by a
 * 6 dB/octave filter, and each part is turned up or down. The two parts always
 * add up to the side, so at 100 % with MONO off nothing changes, bit for bit. */
#include <stdint.h>
#include "emac.h"
#include "width.h"

#define Q31(x) ((int32_t)((x) * 2147483648.0))
#define WORD(id) ((id) - 16)

/* The low cut: a state-variable filter in Zavalishin's form, as in G-EQ, with
 * the damping of a Butterworth, sqrt 2. a1, a2, a3. */
static const int32_t cut[MONOS - 1][3] = {
    { Q31(0.9944617890), Q31(0.0039052624), Q31(0.0000153360) },   /* 60 Hz */
    { Q31(0.9917041956), Q31(0.0058416875), Q31(0.0000344108) },   /* 90 Hz */
    { Q31(0.9889542481), Q31(0.0077673882), Q31(0.0000610062) },   /* 120 Hz */
    { Q31(0.9862119246), Q31(0.0096824240), Q31(0.0000950600) },   /* 150 Hz */
    { Q31(0.9816582684), Q31(0.0128506107), Q31(0.0001682237) },   /* 200 Hz */
    { Q31(0.9771256273), Q31(0.0159896077), Q31(0.0002616527) },   /* 250 Hz */
};
static const int32_t corner[SPLITS] = {         /* 1 - exp(-2 pi f / 48000): 1, 1.5, 2, 3, 4, 6 kHz */
    Q31(0.1226942), Q31(0.1782750), Q31(0.2303346), Q31(0.3247681),
    Q31(0.4076152), Q31(0.5440619),
};

volatile int32_t width_both, width_all;

static int32_t ic1, ic2, low;                   /* what the filters remember */
static int32_t mono, mid, high;                 /* as they are now, Q31: how much of the low cut, width - 1 */
static int32_t both, all;
static int32_t live;

#define MOST (INT32_MAX - 64)                   /* the steps below may round a little past it */

static inline int32_t clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
static int32_t pick(const int16_t *params, int32_t id, int32_t count)
{
    return clamp((params[WORD(id)] + 128) >> 8, 0, count - 1);
}
/* A width knob: -1 to 1, Q31, and exactly 0 in the middle. */
static int32_t knob(const int16_t *params, int32_t id)
{
    int32_t v = params[WORD(id)] - WIDTH_MID;
    if (v < 16 && v > -16) return 0;
    if (v >= WIDTH_FULL - WIDTH_MID - 16) return MOST;
    return v <= 16 - WIDTH_MID ? -MOST : v * (v > 0 ? 133152 : 131071);
}
/* A sixteenth of the way per block, or all of it once near enough: 10 ms. */
static int32_t toward(int32_t now, int32_t to)
{
    int32_t d = (to >> 1) - (now >> 1);         /* the two may be 2.0 apart */
    return d <= 1 << 19 && d >= -(1 << 19) ? to : now + (d >> 3);
}
/* a + b, held within the range */
static inline int32_t add(int32_t a, int32_t b)
{
    int32_t s = (a >> 1) + (b >> 1);
    return s >= 1 << 30 ? INT32_MAX : s < -(1 << 30) ? INT32_MIN : (int32_t)((uint32_t)a + (uint32_t)b);
}

void width(int16_t *params, int32_t *audio, int32_t enabled)
{
    if (!live) {
        if (!enabled) return;
        live = 1;
        ic1 = ic2 = low = mono = mid = high = both = all = 0;
    }
    uint32_t mode = emac_begin();
    int32_t from = pick(params, ID_MONO, MONOS), up = corner[pick(params, ID_SPLIT, SPLITS)];
    const int32_t *c = cut[from ? from - 1 : 0];
    int32_t a1 = c[0], a2 = c[1], a3 = c[2];
    int32_t mono1 = toward(mono, enabled && from ? MOST : 0);
    int32_t mid1 = toward(mid, enabled ? knob(params, ID_MID) : 0);
    int32_t high1 = toward(high, enabled ? knob(params, ID_HIGH) : 0);
    /* The steps for each 4 frames; the ends may be 2.0 apart. */
    int32_t mono_step = (mono1 - mono) >> 3, mid_step = ((mid1 >> 1) - (mid >> 1)) >> 2;
    int32_t high_step = ((high1 >> 1) - (high >> 1)) >> 2;
    int32_t s1 = ic1, s2 = ic2, l1 = low, k = mono, m = mid, h = high, lr = 0, sq = 0;

    for (int32_t g = 0; g < 8; g++) {
        for (int32_t i = 0; i < 4; i++, audio += 2) {
            int32_t l = audio[0], r = audio[1], side = (l >> 3) - (r >> 3);     /* a quarter of the side */
            int32_t v = side - s2, v1, v2, bass, change;
            fm22(a1, s1, a2, v, a2, s1, a3, v, v1, v2);
            v2 += s2;
            s1 = 2 * v1 - s1;
            s2 = 2 * v2 - s2;
            bass = fm(Q31(0.4142136), v1) + v1 + v2;                            /* all but the filter's highs */
            bass = fm(k, bass);
            side -= bass;
            l1 += fm(up, side - l1);
            change = clamp(fm2(m, l1, h, side - l1) - bass, -(1 << 29), (1 << 29) - 1) << 2;
            audio[0] = add(l, change);
            audio[1] = add(r, -change);
        }
        k += mono_step; m += mid_step; h += high_step;

        int32_t l = audio[-2] >> 2, r = audio[-1] >> 2;
        lr += fm(l, r);
        sq += fm2(l, l, r, r) >> 1;
    }
    ic1 = s1; ic2 = s2; low = l1;
    mono = mono1; mid = mid1; high = high1;
    both += (lr - both) >> 7;                   /* over 85 ms */
    all += (sq - all) >> 7;
    width_both = both;
    width_all = all;
    if (!enabled && !mono && !mid && !high) {
        live = 0;
        width_both = width_all = 0;
    }
    emac_end(mode);
}
