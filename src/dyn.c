/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A one-band dynamic EQ for the Analog Heat +FX, the audio part. Written for
 * this project. The filter is the same kind as G-EQ's: a state-variable filter
 * in the "topology preserving" form (Zavalishin), with a bell mix after Andrew
 * Simper's.
 *
 * One filter per channel picks out the band. Its output is both what the
 * detector listens to and what is added to or taken from the sound:
 *   out = in + (gain - 1) band
 * so at 0 dB the sound passes bit for bit, a changing gain needs no new filter
 * numbers, and nothing is delayed.
 *
 * Detector, every 8 frames, both channels together: the band's highest peak
 * over the last half to whole cycle of FREQ, in decibels, against THR. Above
 * it, the band is turned down (or up) by 2/3 dB per dB, up to RANGE, with a
 * 6 dB knee. SPEED smooths the gain. */
#include <stdint.h>
#include "emac.h"
#include "log2.h"
#include "dyn.h"
#include "geq_tables.h"

#define WORD(id) ((id) - 16)
#define DOWN 6                                  /* full scale in the filter: 2^25 */
#define KNEE DB(3)                              /* to either side of THR */
#define SLOPE 1431655765                        /* 2/3, Q31 */

/* 1 - exp(-1 / (6000 t)), Q31: 0.5, 2, 5, 15, 40 ms and 40, 80, 150, 300, 600 ms */
static const int32_t attacks[DYN_SPEEDS] = { 608744375, 171703312, 70402888, 23728858, 8929233 };
static const int32_t releases[DYN_SPEEDS] = { 8929233, 4469267, 2384768, 1192715, 596440 };
#define FADE 35494783                           /* when switched off: 10 ms */

struct dyn_band {                               /* dyn_band.s knows the first four lines */
    int32_t a1, a2, a3;                         /* Q31 */
    int32_t mem[2][2];                          /* the filter's memory, left and right */
    int32_t peak;                               /* the highest in this half cycle, */
    int32_t before, count;                      /* and in the last; groups done of this one */
    int32_t half;                               /* half a cycle, in groups of 8 frames */
    int32_t g, k;                               /* Q28 */
    int32_t scale;                              /* k and the peaks' scale, log2 Q16 */
    int32_t gain;                               /* log2, Q24 */
    int32_t mul;                                /* (the same as a factor, less 1) times k, Q27 */
    int32_t live;
};
static struct dyn_band band;
volatile int32_t dyn_level = DYN_QUIET, dyn_gain;

/* A sixteenth of the way per block, or all of it once near enough: 10 ms. */
static int32_t toward(int32_t now, int32_t to)
{
    int32_t d = to - now, near = (to >> 10) + 16;
    return d < near && d > -near ? to : now + (d >> 4);
}

static void coefficients(struct dyn_band *b)
{
    int32_t g = b->g;
    int32_t den = (1 << 26) + 2 * fm(g, g + b->k);          /* Q26, 1 to 11 */
    uint32_t r = 0x80000000u / (uint32_t)(den >> 11);       /* 1 / den, Q16 */
    int32_t a = (r > 65535 ? 65535 : r) << 15;              /* Q31, then finer: */
    a += fm(a, ((1 << 26) - fm(den, a)) * 32);
    b->a1 = a;
    b->a2 = fm(g, a) << 3;
    b->a3 = fm(g, b->a2) << 3;
    b->half = 52707179 / g + 1;                             /* pi / 16 / g */
    if (b->half < 3) b->half = 3;
    b->scale = log2q(b->k) - ((28 + 27) << 16);
}

/* 8 frames; see dyn_band.s. */
#ifdef __m68k__
void dyn_group(int32_t *audio, struct dyn_band *b, int32_t mul, int32_t step);
#else
static void dyn_group(int32_t *audio, struct dyn_band *b, int32_t mul, int32_t step)
{
    for (int32_t ch = 0; ch < 2; ch++) {
        int32_t l1 = b->mem[ch][0], l2 = b->mem[ch][1], m = mul;
        for (int32_t *p = audio + ch; p < audio + 16; p += 2) {
            int32_t u = (*p >> DOWN) - l2, v1, v2;
            fm22(b->a1, l1, b->a2, u, b->a2, l1, b->a3, u, v1, v2);
            l1 = 2 * v1 - l1;
            l2 += 2 * v2;
            v1 *= 4;                                        /* full scale: 2^27 */
            if (mul | step) {
                m += step;
                *p = dyn_clamp((*p >> 3) + fm(m, v1) * 32, -(1 << 28), (1 << 28) - 1) * 8;
            }
            if (v1 < 0) v1 = -v1;
            if (v1 > b->peak) b->peak = v1;
        }
        b->mem[ch][0] = l1; b->mem[ch][1] = l2;
    }
}
#endif

static void one_band(struct dyn_band *b, const int16_t *params, int32_t *audio, int32_t enabled)
{
    if (!b->live && !enabled) return;

    int32_t pos = dyn_pos(params[WORD(ID_DFREQ)]), g = eq_tan[pos >> 8];
    g += fm(eq_tan[(pos >> 8) + 1] - g, (pos & 255) << 23);
    /* N octaves: 1/Q = 2^(N/2) - 2^(-N/2) */
    int32_t n = pow2(dyn_octaves(params[WORD(ID_DWIDTH)])) >> 13;
    int32_t k = pow2(n) - pow2(-n);

    if (!b->live) {                             /* start in tune, empty and at 0 dB */
        b->mem[0][0] = b->mem[0][1] = b->mem[1][0] = b->mem[1][1] = 0;
        b->peak = b->before = b->count = b->gain = b->mul = 0;
        b->g = g;
        b->k = k;
        b->live = 1;
        coefficients(b);
    } else if (g != b->g || k != b->k) {
        b->g = toward(b->g, g);
        b->k = toward(b->k, k);
        coefficients(b);
    }

    int32_t thr = dyn_thr(params[WORD(ID_DTHR)]) + REFERENCE - b->scale;    /* on the peaks' scale */
    int32_t range = dyn_range(params[WORD(ID_DRANGE)]), most = range < 0 ? -range : range;
    int32_t speed = dyn_clamp((params[WORD(ID_DSPEED)] + 128) >> 8, 0, DYN_SPEEDS - 1);
    int32_t attack = attacks[speed], release = releases[speed], top = 0;
    if (!enabled) { most = 0; release = FADE; }

    for (int32_t i = 0; i < 4; i++, audio += 16) {
        int32_t level = b->before > b->peak ? b->before : b->peak, want = 0;
        if (level > top) top = level;
        int32_t over = log2q(level) - thr;
        if (over > -KNEE) {
            if (over < KNEE) { over += KNEE; over = over * (over >> 8) / (4 * KNEE >> 8); }
            want = fm(SLOPE, over);
            if (want > most) want = most;
            if (range < 0) want = -want;
        }
        int32_t d = want * 256 - b->gain;
        /* outwards is attack, back to 0 dB is release */
        b->gain += fm((b->gain < 0 ? d < 0 : b->gain > 0 ? d > 0 : 1) ? attack : release, d);
        if (!want && b->gain < 8192 && b->gain > -8192) b->gain = 0;
        int32_t from = b->mul, to = b->gain ? fm(pow2(b->gain >> 8) - ONE28, b->k) * 4 : 0;
        b->mul = to;
        dyn_group(audio, b, from, (to - from) >> 3);
        if (++b->count >= b->half) { b->count = 0; b->before = b->peak; b->peak = 0; }
    }
    top = log2q(top) + b->scale - REFERENCE;
    if (top > dyn_level) dyn_level = top;
    dyn_gain = b->gain >> 8;
    if (!enabled && !b->gain) { b->live = 0; dyn_gain = 0; }
}

void dyn(int16_t *params, int32_t *audio, int32_t enabled)
{
    uint32_t mode = emac_begin();
    one_band(&band, params, audio, enabled);
#ifdef TWO_BANDS                                /* only to measure what a second one costs */
    static struct dyn_band second;
    one_band(&second, params, audio, enabled);
#endif
    emac_end(mode);
}
