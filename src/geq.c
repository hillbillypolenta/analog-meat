/* SPDX-License-Identifier: GPL-2.0-or-later */
/* G-EQ for the Analog Heat +FX, the audio part: a four-band EQ after the SSL
 * G-series console's, ported from FLEXMODS' mods/geq/geq.c
 * (https://github.com/ceredmeat/FLEXMODS).
 *
 * Each band is a state-variable filter in the "topology preserving" form
 * (Zavalishin), with the bell and shelf mixes after Andrew Simper's. It adds
 * no delay. The bells are "proportional Q": narrower the more they boost or
 * cut.
 *
 * What differs from the original: the settings are the +FX's own parameters,
 * so presets, MIDI and modulation reach them; the filters glide to new
 * settings instead of jumping, so knobs, types and on/off don't click; the
 * coefficients are worked out in 32 bits; and the mids' width is continuous. */
#include <stdint.h>
#include "emac.h"
#include "log2.h"
#include "geq.h"
#include "geq_tables.h"

#define SQRT2 379625062                         /* Q28 */
/* Samples: full scale is 2^31 outside and 2^25 in the filters. What goes from
 * band to band is held 9.5 dB above that, so no sum inside can wrap. */
#define DOWN 6
#define FULL_SCALE (1 << 25)
#define CEIL (3 * FULL_SCALE)

struct want { int32_t g, k, m0, m1, m2; };      /* Q28 */
struct band {                                   /* geq_band.s knows this layout */
    struct want now;
    int32_t a1, a2, a3;                         /* Q31 */
    int32_t mem[2][2];                          /* the filter's memory, left and right */
    int32_t live;
};
static struct band bands[BANDS];

/* The settings -> the numbers to glide to. */
static void work_out(struct want *w, int32_t b, const int16_t *params)
{
    int32_t pos = freq_pos(b, params[WORD(ID_FREQ) + b]);
    int32_t i = pos >> 8, g = eq_tan[i];
    int32_t la = clamp(params[WORD(ID_GAIN) + b] - MID, -0x3f00, 0x3f00);
    int32_t type = b == LF ? params[WORD(ID_LTYPE)] : b == HF ? params[WORD(ID_HTYPE)] : BELL << 8;

    /* The OS glides `params` to new settings and may stop just short of them. */
    if (la > -16 && la < 16) la = 0;
    type = (type + 128) >> 8;

    g += fm(eq_tan[i + 1] - g, (pos & 255) << 23);
    w->k = SQRT2;
    if (type == HIGHPASS) {
        w->g = g;
        w->m0 = ONE28; w->m1 = -SQRT2; w->m2 = -ONE28;
        return;
    }
    /* A = 10^(dB / 40), 15 dB at the ends */
    la = la * 5184 >> 10;                                   /* log2 A, Q16 */
    int32_t A = pow2(la), A2 = pow2(2 * la);
    if (type == BELL) {
        int32_t q = 32768;                                  /* log2 1/Q, Q16 */
        if (b == LMF || b == HMF)                           /* Q 0.5 to 3 */
            q = 65536 - clamp(params[WORD(b == LMF ? ID_LMQ : ID_HMQ)], 0, FULL) * 167 / 32;
        w->g = g;
        w->k = pow2(q - la);
        w->m0 = ONE28; w->m1 = fm(pow2(q), A - pow2(-la)) << 3; w->m2 = 0;
    } else if (b == LF) {
        w->g = fm(g, pow2(-la / 2)) << 3;
        w->m0 = ONE28; w->m1 = fm(SQRT2, A - ONE28) << 3; w->m2 = A2 - ONE28;
    } else {
        w->g = fm(g, pow2(la / 2)) << 3;
        w->m0 = A2; w->m1 = fm(fm(SQRT2, ONE28 - A) << 3, A) << 3; w->m2 = ONE28 - A2;
    }
}

static int32_t flat(const struct want *w)
{
    return w->m0 == ONE28 && !w->m1 && !w->m2;
}

static void coefficients(struct band *b)
{
    int32_t g = b->now.g;
    int32_t den = (1 << 26) + 2 * fm(g, g + b->now.k);      /* Q26, 1 to 16 */
    uint32_t r = 0x80000000u / (uint32_t)(den >> 11);       /* 1 / den, Q16 */
    int32_t a = (r > 65535 ? 65535 : r) << 15;              /* Q31, then finer: */
    a += fm(a, ((1 << 26) - fm(den, a)) << 5);
    b->a1 = a;
    b->a2 = fm(g, a) << 3;
    b->a3 = fm(g, b->a2) << 3;
}

/* One band over the block. step: what the mix grows by each frame, or 0. */
#ifdef __m68k__
void geq_band(int32_t *audio, struct band *b, const int32_t *step);     /* geq_band.s */
#else
static void geq_band(int32_t *audio, struct band *b, const int32_t *step)
{
    for (int32_t ch = 0; ch < 2; ch++) {
        int32_t *p = audio + ch, l1 = b->mem[ch][0], l2 = b->mem[ch][1];
        int32_t m0 = b->now.m0, m1 = b->now.m1, m2 = b->now.m2;
        for (int32_t n = 0; n < 32; n++, p += 2) {
            int32_t v = *p, u = v - l2;
            int32_t v1 = fm2(b->a1, l1, b->a2, u), v2 = l2 + fm2(b->a2, l1, b->a3, u);
            if (step) { m0 += step[0]; m1 += step[1]; m2 += step[2]; }
            l1 = 2 * v1 - l1;
            l2 = 2 * v2 - l2;
            *p = clamp(fm3(m0, v, m1, v1, m2, v2), -(CEIL >> 3), CEIL >> 3) << 3;
        }
        b->mem[ch][0] = l1; b->mem[ch][1] = l2;
    }
}
#endif

/* A sixteenth of the way, or all of it once that is near enough: 10 ms. */
static int32_t toward(int32_t now, int32_t to)
{
    int32_t d = to - now, near = (to >> 10) + 16;
    return d < near && d > -near ? to : now + (d >> 4);
}

void geq(int16_t *params, int32_t *audio, int32_t enabled)
{
    struct want to[BANDS];
    uint32_t mode = emac_begin();
    int32_t any = 0;

    for (int32_t i = 0; i < BANDS; i++) {
        struct band *b = &bands[i];
        work_out(&to[i], i, params);
        if (!enabled) { to[i].m0 = ONE28; to[i].m1 = to[i].m2 = 0; }
        if (!b->live) {
            if (flat(&to[i])) continue;
            /* Start flat, in tune and empty. */
            b->now = to[i];
            b->now.m0 = ONE28; b->now.m1 = b->now.m2 = 0;
            b->mem[0][0] = b->mem[0][1] = b->mem[1][0] = b->mem[1][1] = 0;
            coefficients(b);
            b->live = 1;
        }
        any = 1;
    }
    if (any) {
        for (int32_t i = 0; i < 64; i++) audio[i] >>= DOWN;
        for (int32_t i = 0; i < BANDS; i++) {
            struct band *b = &bands[i];
            struct want *w = &to[i];
            if (!b->live) continue;
            int32_t g = toward(b->now.g, w->g), k = toward(b->now.k, w->k);
            if (g != b->now.g || k != b->now.k) {
                b->now.g = g; b->now.k = k;
                coefficients(b);
            }
            int32_t m0 = toward(b->now.m0, w->m0), m1 = toward(b->now.m1, w->m1);
            int32_t m2 = toward(b->now.m2, w->m2);
            if (m0 != b->now.m0 || m1 != b->now.m1 || m2 != b->now.m2) {
                int32_t d[3] = { (m0 - b->now.m0) >> 5, (m1 - b->now.m1) >> 5,
                                 (m2 - b->now.m2) >> 5 };
                geq_band(audio, b, d);
                b->now.m0 = m0; b->now.m1 = m1; b->now.m2 = m2;
            } else {
                geq_band(audio, b, 0);
                if (flat(w) && flat(&b->now)) b->live = 0;
            }
        }
        for (int32_t i = 0; i < 64; i++)
            audio[i] = clamp(audio[i], -FULL_SCALE, FULL_SCALE - 1) << DOWN;
    }
    emac_end(mode);
}
