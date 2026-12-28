/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A transient shaper for the Analog Heat +FX, the audio part. Written for this
 * project; the idea, two envelopes compared instead of a threshold, is after
 * SPL's Transient Designer. Not made or endorsed by SPL.
 *
 * It works in decibels, every 4 frames, for both channels together:
 *   level   the highest peak of the last 13 ms, so that the swing of a low note
 *           does not count, and quickly smoothed on the way down
 *   slow    the same, but late on the way up. ATTACK turns the sound up or down
 *           by how far level is ahead of it: the first 20 ms or so of a hit
 *   long    the same, but late on the way down. SUSTAIN goes by how far level
 *           has dropped below it: what follows a hit
 * So a hit counts by how far it stands out, at any volume, and a steady sound
 * is left alone, and so is the ripple of chords, up to 1 dB. No look-ahead and no delay. */
#include <stdint.h>
#include "emac.h"
#include "log2.h"
#include "trans.h"

#define Q31(x) ((int32_t)((x) * 2147483648.0))
#define WORD(id) ((id) - 16)
#define MOST DB(12)                             /* what ATTACK and SUSTAIN can each do */
#define IGNORE DB(1)                            /* a mix's own ripple */
#define FLOOR (REFERENCE + DB(-54))             /* quieter than this is silence */
enum { WARM = 32,                               /* 21 ms: first learn how loud it is */
       BINS = 13, BIN = 12 };                   /* the last 13 ms, in bins of 12 groups */

/* 1 - exp(-1 / (12000 t)) */
#define DROP Q31(0.0165285)                     /* level on the way down: 5 ms */
#define SLOW Q31(0.0041580)                     /* slow on the way up: 20 ms */
#define LONG Q31(0.00033328)                    /* long on the way down: 250 ms */
#define EASE Q31(0.1535183)                     /* the gain: 0.5 ms */

volatile int32_t trans_up, trans_down;

static int32_t bin[BINS], this, filled;         /* the highest peak in each, Q31 */
static int32_t level, slow, longer;             /* log2, Q24 */
static int32_t shape;                           /* the shaper's gain, log2, Q24 */
static int32_t blend, out, gain = ONE28;        /* as they are now: Q31, log2 Q16, Q28 */
static int32_t live;                            /* blocks since it was switched on, up to WARM */

static inline int32_t clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
/* A knob with a middle: -1 to 1, Q31, and exactly 0 there. */
static int32_t knob(const int16_t *params, int32_t id)
{
    int32_t v = params[WORD(id)] - TRANS_MID;
    if (v < 16 && v > -16) return 0;
    if (v >= TRANS_FULL - TRANS_MID - 16) return INT32_MAX;
    return v <= 16 - TRANS_MID ? -INT32_MAX : v * (v > 0 ? 133152 : 131071);
}
/* A sixteenth of the way per block, or all of it once near enough: 10 ms. */
static int32_t toward(int32_t now, int32_t to, int32_t near)
{
    int32_t d = to - now;
    return d <= near && d >= -near ? to : now + (d >> 4);
}

void trans(int16_t *params, int32_t *audio, int32_t enabled)
{
    if (!live) {
        if (!enabled) return;
        live = 1;
        for (int32_t i = 0; i < BINS; i++) bin[i] = 0;
        this = filled = shape = blend = out = 0;
        level = slow = longer = FLOOR * 256;
        gain = ONE28;
    }
    if (live < WARM) live++;
    uint32_t mode = emac_begin();
    int32_t attack = knob(params, ID_ATTACK), sustain = knob(params, ID_SUSTAIN);
    int32_t mix = clamp(params[WORD(ID_BLEND)], 0, TRANS_FULL);
    mix = mix > TRANS_FULL - 16 ? INT32_MAX : mix < 16 ? 0 : mix * 66052;
    blend = toward(blend, enabled ? mix : 0, 1 << 20);
    int32_t out1 = toward(out, enabled ? fm(knob(params, ID_LEVEL), DB(12)) : 0, 16);

    int32_t before = 0;                         /* the highest of the full bins; changes with them */
    for (int32_t i = 0; i < BINS; i++)
        if (i != this && bin[i] > before) before = bin[i];

    for (int32_t g = 0; g < 8; g++, audio += 8) {
        int32_t peak = bin[this];
        for (int32_t i = 0; i < 8; i++) {
            int32_t a = audio[i];
            if (a < 0) a = ~a;
            if (a > peak) peak = a;
        }
        bin[this] = peak;
        int32_t in = log2q(peak > before ? peak : before) - (31 << 16);
        in = (in < FLOOR ? FLOOR : in) * 256;
        if (++filled == BIN) {
            filled = 0;
            this = this == BINS - 1 ? 0 : this + 1;
            bin[this] = before = 0;
            for (int32_t i = 0; i < BINS; i++)
                if (bin[i] > before) before = bin[i];
        }

        level = in > level ? in : level + fm(DROP, in - level);
        slow = level < slow ? level : slow + fm(SLOW, level - slow);
        longer = level > longer ? level : longer + fm(LONG, level - longer);

        if (live < WARM) slow = longer = level;
        int32_t ahead = clamp(level - slow - IGNORE * 256, 0, MOST * 256);
        int32_t behind = clamp(longer - level - IGNORE * 256, 0, MOST * 256);
        int32_t want = clamp(fm2(attack, ahead, sustain, behind), -MOST * 256, MOST * 256);
        shape += fm(EASE, want - shape);
        if (!want && shape < 4096 && shape > -4096) shape = 0;

        int32_t db = shape >> 8;
        if (db > trans_up) trans_up = db;
        if (db < trans_down) trans_down = db;
        /* dry and wet are one gain, so nothing is smeared */
        int32_t next = ONE28 + fm(blend, pow2(db) - ONE28);
        out = g == 7 ? out1 : out + ((out1 - out) >> 3);
        if (out) next = clamp(fm(next, pow2(out)), 0, (1 << 28) - 1) << 3;
        if (gain != ONE28 || next != ONE28) {
            int32_t step = (next - gain) >> 2, v = gain;
            for (int32_t i = 0; i < 8; i += 2) {
                int32_t l = audio[i], r = audio[i + 1];
                v += step;
                fmx1(v, l, r, l, r);
                audio[i] = clamp(l, -(1 << 28), (1 << 28) - 1) << 3;
                audio[i + 1] = clamp(r, -(1 << 28), (1 << 28) - 1) << 3;
            }
            gain = next;
        }
    }
    if (!enabled && !blend && !out && gain == ONE28) {
        live = 0;
        trans_up = trans_down = 0;
    }
    emac_end(mode);
}
