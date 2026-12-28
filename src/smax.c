/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SONIC MAX for the Analog Heat +FX, the audio part: an enhancer after the BBE
 * 822A Sonic Maximizer, ported from FLEXMODS' mods/maximizer/maximizer.c
 * (https://github.com/ceredmeat/FLEXMODS). Not made or endorsed by BBE Sound.
 *
 * It splits the sound in three: below 150 Hz, the middle, and the top above
 * 1.2 kHz or higher. The top is turned up by how much the music lacks it right
 * now (PROCESS), the bottom by a fixed amount (LOW). The three always add up to
 * the sound, so with both at 0 nothing changes. PHASE holds the lows and mids
 * back a little with two all-passes, so the top arrives first: up to 2.4 ms for
 * the lows. At 0 it is not there at all and nothing is delayed.
 *
 * What differs from the original: the settings are the +FX's own parameters;
 * gains slide within a block instead of stepping; phase, saturation and on/off
 * fade, so they don't click; there is more room above full scale; PHASE stops
 * at 100 %; the saturation keeps quiet sounds at their level and bends the
 * loud ones, where the original also turned everything up. */
#include <stdint.h>
#include "emac.h"
#include "log2.h"
#include "smax.h"

#define Q31(x) ((int32_t)((x) * 2147483648.0))
#define WORD(id) ((id) - 16)
#define LOWS Q31(0.0194434)                     /* 1 - exp(-2 pi f / 48000): 150 Hz */
static const int32_t corner[CORNERS] = { Q31(0.1453635), Q31(0.2695965), Q31(0.4665105) };    /* 1.2, 2.4, 4.8 kHz */
static const uint8_t rise[SPEEDS] = { 6, 4, 2 }, fall[SPEEDS] = { 9, 7, 5 };

volatile int32_t smax_top, smax_bottom, smax_level[3];

/* What the filters remember, left and right. */
static struct { int32_t x0, y0, x1, y1; } phase[2];
static struct { int32_t low1, low2, high; } split[2];
/* As they are now. Gains are Q28; top and bottom are what is added to 1. */
static int32_t top, bottom, out = ONE28;
static int32_t shifted, bent;                   /* how much of the phase part and the saturation, Q31 */
static int32_t level[3];                        /* the bands' peaks, Q28 */
static int32_t live;

static inline int32_t clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
/* A knob's value. The OS glides `params` and may stop just short of the ends. */
static int32_t knob(const int16_t *params, int32_t id)
{
    int32_t v = params[WORD(id)];
    return v < 16 ? 0 : v > SMAX_FULL - 16 ? SMAX_FULL : v;
}
static int32_t pick(const int16_t *params, int32_t id, int32_t count)
{
    return clamp((params[WORD(id)] + 128) >> 8, 0, count - 1);
}
/* A sixteenth of the way per block, or all of it once near enough: 10 ms. */
static int32_t toward(int32_t now, int32_t to, int32_t near)
{
    int32_t d = to - now;
    return d <= near && d >= -near ? to : now + (d >> 4);
}

/* An all-pass delays by about 1 / (pi f) below its corner. t is tan(pi f / fs)
 * in Q28, up to 1; the result is (t - 1) / (t + 1), Q31. */
static int32_t allpass(int32_t t)
{
    return (int32_t)(0x80000000u + ((uint32_t)((t << 2) / ((ONE28 + t) >> 14)) << 16));
}

/* The phase part: corners at 150 Hz and 1.2 kHz, higher (so less delay) as
 * PHASE goes down. Q28 in and out, held within twice full scale. */
static void shift_phase(int32_t *x, int32_t amount)
{
    int32_t t = 168667200 / amount, c0, c1, w = shifted;
    int32_t lx0 = phase[0].x0, ly0 = phase[0].y0, lx1 = phase[0].x1, ly1 = phase[0].y1;
    int32_t rx0 = phase[1].x0, ry0 = phase[1].y0, rx1 = phase[1].x1, ry1 = phase[1].y1;
    enum { MOST = (1 << 29) - 1 };

    c0 = allpass(t > 528416 ? ONE28 : t * 508);
    c1 = allpass(t > 66052 ? ONE28 : t * 4064);
    for (int32_t i = 0; i < 64; i += 2) {
        int32_t l = x[i], r = x[i + 1], a, b, c, d;
        fmx1(c0, l - ly0, r - ry0, a, b);
        a = clamp(a + lx0, -MOST, MOST);
        b = clamp(b + rx0, -MOST, MOST);
        lx0 = l; rx0 = r; ly0 = a; ry0 = b;
        fmx1(c1, a - ly1, b - ry1, c, d);
        c = clamp(c + lx1, -MOST, MOST);
        d = clamp(d + rx1, -MOST, MOST);
        lx1 = a; rx1 = b; ly1 = c; ry1 = d;
        if (w != INT32_MAX) {
            fmx1(w, c - l, d - r, a, b);
            c = l + a;
            d = r + b;
        }
        x[i] = c;
        x[i + 1] = d;
    }
    phase[0].x0 = lx0; phase[0].y0 = ly0; phase[0].x1 = lx1; phase[0].y1 = ly1;
    phase[1].x0 = rx0; phase[1].y0 = ry0; phase[1].x1 = rx1; phase[1].y1 = ry1;
}

/* The split and the gains: Q28 in, Q24 out. g: gains of the sound, its bottom
 * and its top, over 16, Q31, each with its step for every 4 frames. */
static void enhance(int32_t *x, const int32_t *g, const int32_t *step, int32_t up, int32_t *peak)
{
    int32_t l1 = split[0].low1, l2 = split[0].low2, lh = split[0].high;
    int32_t r1 = split[1].low1, r2 = split[1].low2, rh = split[1].high;
    int32_t g0 = g[0], g1 = g[1], g2 = g[2], p0 = 0, p1 = 0, p2 = 0;

    for (int32_t n = 0; n < 8; n++) {
        for (int32_t i = 0; i < 4; i++, x += 2) {
            int32_t l = x[0], r = x[1], a, b;
            fmx1(LOWS, l - l1, r - r1, a, b); l1 += a; r1 += b;
            fmx1(LOWS, l1 - l2, r1 - r2, a, b); l2 += a; r2 += b;
            fmx1(up, l - lh, r - rh, a, b); lh += a; rh += b;
            fmx3(g0, g1, g2, l, l2, l - lh, r, r2, r - rh, a, b);
            if (!i) {                           /* the bands' levels, from every 4th frame */
                int32_t v = l2 < 0 ? -l2 : l2;
                if (v > p0) p0 = v;
                v = r2 < 0 ? -r2 : r2; if (v > p0) p0 = v;
                v = lh - l2; if (v < 0) v = -v;
                if (v > p1) p1 = v;
                v = rh - r2; if (v < 0) v = -v;
                if (v > p1) p1 = v;
                v = l - lh; if (v < 0) v = -v;
                if (v > p2) p2 = v;
                v = r - rh; if (v < 0) v = -v;
                if (v > p2) p2 = v;
            }
            x[0] = a;
            x[1] = b;
        }
        g0 += step[0]; g1 += step[1]; g2 += step[2];
    }
    split[0].low1 = l1; split[0].low2 = l2; split[0].high = lh;
    split[1].low1 = r1; split[1].low2 = r2; split[1].high = rh;
    peak[0] = p0; peak[1] = p1; peak[2] = p2;
}

/* The saturation: x - 4/27 x^3 up to 1.5, and 1 from there, where 1 is a
 * ceiling from 12 dB above our 0 dB (SAT just on) to 12 dB below it (all the
 * way). Q24 in, Q31 out. */
static void bend(const int32_t *x, int32_t *audio, int32_t sat)
{
    int32_t top_at = REFERENCE + DB(12) - fm(sat * 66052, DB(24));
    int32_t ceiling = pow2(top_at) << 3, over = pow2(-top_at - (5 << 16)) << 3, w = bent;
    const int32_t cube = Q31(0.5925926);
    enum { MOST = 3 << 24 };                    /* 1.5, Q25 */
    for (int32_t i = 0; i < 32; i++, x += 2, audio += 2) {
        int32_t l = clamp(x[0], -(1 << 24), (1 << 24) - 1) << 6;                /* Q30 */
        int32_t r = clamp(x[1], -(1 << 24), (1 << 24) - 1) << 6;
        int32_t a, b, u, v;
        fmx1(over, l, r, u, v);
        u = clamp(u, -MOST, MOST) << 4;                                         /* Q29 */
        v = clamp(v, -MOST, MOST) << 4;
        fmxx(u, u, v, v, a, b);
        a <<= 2; b <<= 2;
        fmxx(a, u, b, v, a, b);
        fmx1(cube, a, b, a, b);
        fmx1(ceiling, u - a, v - b, a, b);                                      /* Q29 */
        if (w != INT32_MAX) {
            l >>= 1; r >>= 1;
            fmx1(w, a - l, b - r, a, b);
            a += l; b += r;
        }
        audio[0] = clamp(a, -(1 << 29), (1 << 29) - 1) << 2;
        audio[1] = clamp(b, -(1 << 29), (1 << 29) - 1) << 2;
    }
}

void smax(int16_t *params, int32_t *audio, int32_t enabled)
{
    if (!live) {
        if (!enabled) return;
        live = 1;
        for (int32_t c = 0; c < 2; c++) {
            phase[c].x0 = phase[c].y0 = phase[c].x1 = phase[c].y1 = 0;
            split[c].low1 = split[c].low2 = split[c].high = 0;
        }
        level[0] = level[1] = level[2] = top = bottom = shifted = bent = 0;
        out = ONE28;
    }
    uint32_t mode = emac_begin();
    int32_t prc = knob(params, ID_PRC), phs = knob(params, ID_PHS), sat = knob(params, ID_SAT);
    int32_t speed = pick(params, ID_SPD, SPEEDS), v = params[WORD(ID_OUT)] - SMAX_MID;
    int32_t up = corner[pick(params, ID_XOV, CORNERS)];

    if (v < 16 && v > -16) v = 0;                           /* OUT: 0x3f00 is 12 dB */
    int32_t want = enabled ? pow2(clamp(v, -0x3f00, 0x3f00) * 130623 / 16128) : ONE28;
    int32_t out1 = toward(out, want, 1 << 14);
    want = enabled ? knob(params, ID_LOW) * 66052 >> 2 : 0; /* LOW: up to 3 times */
    int32_t bottom1 = toward(bottom, want, 1 << 14);

    /* PROCESS, all the way up: the top comes out 4 times as loud when it is 0.3
     * of the mids or less, and twice when it's 0.9 or more; 3 times in silence */
    int32_t dull = ONE28 / 2;
    if (level[1] >= 4096) {
        int32_t bright = log2q(level[2]) - log2q(level[1]);
        dull = clamp((Q31(0.9 / 8) - pow2(bright > 65536 ? 65536 : bright)) / 3 * 5, 0, ONE28);
    }
    want = enabled ? fm(prc * 66052, ONE28 + 2 * dull) : 0;
    int32_t d = want - top, top1;
    if (!enabled) top1 = toward(top, 0, 1 << 14);
    else top1 = d < 4096 && d > -4096 ? want : top + (d >> (d > 0 ? rise[speed] : fall[speed]));

    shifted = toward(shifted, enabled && phs ? INT32_MAX : 0, 1 << 20);
    bent = toward(bent, enabled && sat ? INT32_MAX : 0, 1 << 20);

    /* over 16, Q31 */
    int32_t from[3] = { out >> 1, fm(out, bottom) << 2, fm(out, top) << 2 };
    int32_t step[3] = { (out1 >> 1) - from[0], (fm(out1, bottom1) << 2) - from[1],
                        (fm(out1, top1) << 2) - from[2] };
    int32_t neutral = out == ONE28 && out1 == ONE28 && !bottom && !bottom1 && !top && !top1
                      && !shifted && !bent;
    int32_t x[64], peak[3];

    for (int32_t i = 0; i < 3; i++) step[i] >>= 3;
    for (int32_t i = 0; i < 64; i++) x[i] = audio[i] >> 3;
    if (shifted) shift_phase(x, phs < 16 ? 16 : phs);
    enhance(x, from, step, up, peak);
    if (bent) bend(x, audio, sat);
    else if (!neutral)
        for (int32_t i = 0; i < 64; i++) audio[i] = clamp(x[i], -(1 << 24), (1 << 24) - 1) << 7;

    for (int32_t i = 0; i < 3; i++) {
        d = peak[i] - level[i];
        level[i] += d >> (d > 0 ? 2 : 5);                   /* quick up, slower down */
        smax_level[i] = level[i];
    }
    out = out1; bottom = bottom1; top = top1;
    smax_top = log2q(ONE28 + top) - (28 << 16);
    smax_bottom = log2q(ONE28 + bottom) - (28 << 16);
    if (!enabled && neutral) {
        live = 0;
        smax_top = smax_bottom = 0;
        smax_level[0] = smax_level[1] = smax_level[2] = 0;
    }
    emac_end(mode);
}
