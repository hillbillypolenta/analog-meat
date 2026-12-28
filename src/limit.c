/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A true-peak limiter for the Analog Heat +FX, the audio part.
 *
 * It looks ahead by delaying the sound 0.5, 1 or 2 ms, so the gain is already
 * down when a peak arrives. Peaks are measured between the samples too, at four
 * times the rate (limit_peaks.s). Every 4 frames, for both channels together:
 * how much gain would keep this moment under the ceiling; the least of that over
 * the look-ahead; let go slowly after it; then two moving averages as long as
 * the look-ahead, for a smooth way down that still ends in time. Whatever is
 * left above the ceiling is cut off, so nothing passes it.
 *
 * Off means bypassed, without the delay. */
#include <stdint.h>
#include "emac.h"
#include "log2.h"
#include "limit.h"

#define Q31(x) ((int32_t)((x) * 2147483648.0))
#define WORD(id) ((id) - 16)
#define ONE26 (1 << 26)

enum { GROUPS = 8, RING = 128, BEFORE = 7,      /* frames; the detector's filters look 7 back */
       GAINS = 32,                              /* the gains' rings, in groups */
       FADE = 8 };                              /* blocks: 5 ms */

/* Each moving average, in groups of 4 frames. The delay is 8 frames times this. */
static const uint8_t span[LOOKS] = { 3, 6, 12 };
static const int32_t one_nth[LOOKS] = { Q31(1. / 3), Q31(1. / 6), Q31(1. / 12) };
/* 1 - exp(-1 / (12000 t)) */
static const int32_t letgo[RELEASES] = {
    Q31(0.0013879), Q31(0.0041580), Q31(0.0016653), Q31(0.00083299), Q31(0.00041658), Q31(0.00020831),
};                                              /* Auto's fast part 60 ms; 20, 50, 100, 200, 400 ms */
#define DIG_IN Q31(0.0010411)                   /* Auto: how fast it learns of lasting reduction, 80 ms */
#define FORGET Q31(0.00016665)                  /* and forgets it, 500 ms */

volatile int32_t limit_gr;

static int32_t line[2 * (BEFORE + RING)];       /* the sound; its last BEFORE frames are also in front */
static int32_t need[4][GAINS];                  /* gains, Q26: the least of the last 1, 3, 6 and 12 */
static int32_t held[GAINS], first[GAINS];
static int32_t sum1, sum2;                      /* of the last span[look] of held and of first */
static int32_t now, lasting, node;              /* released gain; its long-term level; what the sound got */
static int32_t at, slot;                        /* where the next block and the next group go */
static int32_t gain;                            /* GAIN, Q28 */
static int32_t cut[4];                          /* CEIL in the last blocks, Q28 */
static int32_t look;
static int32_t live, tap, last_tap, fading;     /* a tap: 0 the plain sound, or 1 + look */

/* The filters for a quarter and a half between two samples; three quarters is
 * the quarter's backwards. Flat to 18 kHz, or a little too careful. */
const int32_t limit_quarter[8] = {
    Q31(-0.02853), Q31(0.06805), Q31(-0.1602), Q31(0.903), Q31(0.30214), Q31(-0.11574), Q31(0.05682), Q31(-0.02554),
};
const int32_t limit_half[4] = { Q31(-0.03813), Q31(0.08762), Q31(-0.19015), Q31(0.64066) };

/* The highest true peak of each 4 frames, either channel, Q31. x: 7 frames before
 * the block's first. Frame n is judged from the sample 4 back to the one after it. */
#ifdef __m68k__
void limit_peaks(const int32_t *x, int32_t *peak);
#else
static void limit_peaks(const int32_t *x, int32_t *peak)
{
    for (int32_t g = 0; g < GROUPS; g++) {
        int32_t most = 0;
        for (int32_t i = 0; i < 8; i++, x++) {
            int64_t a = 0, b = 0, c = 0;
            for (int32_t k = 0; k < 8; k++) {
                a += (int64_t)limit_quarter[k] * x[2 * k];
                b += (int64_t)limit_quarter[7 - k] * x[2 * k];
                c += (int64_t)limit_half[k < 4 ? k : 7 - k] * x[2 * k];
            }
            int32_t v[4] = { emac_out(a), emac_out(b), emac_out(c), x[6] };
            for (int32_t k = 0; k < 4; k++) {
                int32_t m = v[k] < 0 ? ~v[k] : v[k];
                if (m > most) most = m;
            }
        }
        peak[g] = most;
    }
}
#endif

static inline int32_t clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
static inline int32_t lesser(int32_t a, int32_t b) { return a < b ? a : b; }
/* A knob's value. The OS glides `params` and may stop just short of the ends. */
static int32_t knob(const int16_t *params, int32_t id)
{
    int32_t v = params[WORD(id)];
    return v < 16 ? 0 : v > LIMIT_FULL - 16 ? LIMIT_FULL : v;
}
static int32_t pick(const int16_t *params, int32_t id, int32_t count)
{
    return clamp((params[WORD(id)] + 128) >> 8, 0, count - 1);
}

/* Another look-ahead: go on from the gain the sound has now. */
static void settle(int32_t to)
{
    look = to;
    for (int32_t i = 0; i < GAINS; i++) need[3][i] = lesser(need[2][i], need[2][(i - 6) & (GAINS - 1)]);
    for (int32_t i = 0; i < GAINS; i++) held[i] = first[i] = node;
    now = node;
    sum1 = sum2 = node * span[to];
}

/* One block's gains: 9 points, 4 frames apart, times GAIN, Q28. */
static void follow(const int32_t *peak, int32_t threshold, int32_t release, int32_t gain1, int32_t *point)
{
    int32_t n = span[look], nth = one_nth[look], k = letgo[release];
    int32_t step = (gain1 - gain) >> 3, g = gain, least = node;

    point[0] = fm(node, gain) << 5;
    for (int32_t i = 0; i < GROUPS; i++) {
        int32_t want = ONE26, p = peak[i];
        if (p > threshold) want = (threshold / (p >> 15)) << 11;
        /* the least of the last 2 n: twice as many each time */
        need[0][slot] = want;
        want = lesser(want, lesser(need[0][(slot - 1) & (GAINS - 1)], need[0][(slot - 2) & (GAINS - 1)]));
        need[1][slot] = want;
        want = lesser(want, need[1][(slot - 3) & (GAINS - 1)]);
        need[2][slot] = want;
        if (look > 0) want = lesser(want, need[2][(slot - 6) & (GAINS - 1)]);
        need[3][slot] = want;
        if (look > 1) want = lesser(want, need[3][(slot - 12) & (GAINS - 1)]);
        lasting += fm(want < lasting ? DIG_IN : FORGET, want - lasting);
        if (want <= now) now = want;
        else {
            int32_t to = release || lasting > want ? want : lasting;
            if (to > now) now = to - now < 4096 ? to : now + fm(k, to - now);
        }
        sum1 += now - held[(slot - n) & (GAINS - 1)];
        held[slot] = now;
        int32_t v = fm(sum1, nth);
        sum2 += v - first[(slot - n) & (GAINS - 1)];
        first[slot] = v;
        node = fm(sum2, nth);
        if (node < least) least = node;
        g = i == GROUPS - 1 ? gain1 : g + step;
        point[i + 1] = fm(node, g) << 5;
        slot = (slot + 1) & (GAINS - 1);
    }
    int32_t gr = least > ONE26 - 1024 ? 0 : (26 << 16) - log2q(least);
    if (gr > limit_gr) limit_gr = gr;
}

/* The sound as a tap has it: Q31 out. */
static void read_tap(int32_t which, const int32_t *audio, const int32_t *point, int32_t ceiling, int32_t *out)
{
    if (!which) {
        for (int32_t i = 0; i < 64; i++) out[i] = audio[i];
        return;
    }
    int32_t from = at - 8 * span[which - 1];
    for (int32_t i = 0; i < GROUPS; i++, from += 4) {
        const int32_t *x = line + 2 * (BEFORE + (from & (RING - 1)));
        int32_t g = point[i], step = (point[i + 1] - g) >> 2;
        for (int32_t j = 0; j < 4; j++, x += 2, out += 2) {
            int32_t l = x[0], r = x[1];
            fmx1(g, l, r, l, r);
            if (l > ceiling) l = ceiling;
            if (l < -ceiling) l = -ceiling;
            if (r > ceiling) r = ceiling;
            if (r < -ceiling) r = -ceiling;
            out[0] = l << 3;
            out[1] = r << 3;
            g += step;
        }
    }
}

void limit(int16_t *params, int32_t *audio, int32_t enabled)
{
    if (!live) {
        if (!enabled) return;
        for (int32_t i = 0; i < 2 * (BEFORE + RING); i++) line[i] = 0;
        for (int32_t i = 0; i < GAINS; i++) need[0][i] = need[1][i] = need[2][i] = ONE26;
        node = lasting = ONE26;
        gain = 0;
        settle(pick(params, ID_LOOK, LOOKS));
        tap = last_tap = at = slot = fading = 0;
        live = 1;
    }
    uint32_t mode = emac_begin();
    int32_t boost = knob(params, ID_GAIN) * (DB(GAIN_DB) >> 3) / (LIMIT_FULL >> 3);     /* fits 32 bits */
    int32_t top = REFERENCE + (knob(params, ID_CEIL) - LIMIT_FULL) * (DB(CEIL_DB) >> 3) / (LIMIT_FULL >> 3);
    int32_t gain1 = pow2(boost), ceiling = pow2(top);
    int32_t peak[GROUPS], point[GROUPS + 1];

    if (live == 1) {
        gain = gain1;
        cut[0] = cut[1] = cut[2] = cut[3] = ceiling;
    }
    /* A lower CEIL reaches the gain after the look-ahead; cut no lower before. */
    for (int32_t i = 3; i > 0; i--) cut[i] = cut[i - 1];
    cut[0] = ceiling;
    for (int32_t i = 1; i < 4; i++)
        if (cut[i] > ceiling) ceiling = cut[i];
    for (int32_t i = 0; i < 64; i++) line[2 * (BEFORE + at) + i] = audio[i];
    limit_peaks(line + 2 * at, peak);
    if (at == RING - 32)
        for (int32_t i = 0; i < 2 * BEFORE; i++) line[i] = line[2 * RING + i];

    /* On, off or another look-ahead: from one tap to the other in 5 ms. After
     * switching on, first let the line fill. */
    int32_t want = enabled ? 1 + pick(params, ID_LOOK, LOOKS) : 0;
    if (live <= RING / 32) live++;
    else if (!fading && want != tap) {
        last_tap = tap;
        tap = want;
        fading = FADE;
        if (want && want - 1 != look) settle(want - 1);
    }
    follow(peak, pow2(top - boost) << 3, pick(params, ID_REL, RELEASES), gain1, point);
    gain = gain1;

    if (tap || fading) {
        int32_t out[64];
        read_tap(tap, audio, point, ceiling, out);
        if (fading) {
            int32_t old[64], w = Q31(1. / FADE / 32);
            uint32_t v = w * (32 * (FADE - fading));
            read_tap(last_tap, audio, point, ceiling, old);
            for (int32_t i = 0; i < 64; i += 2, v += w) {
                int32_t a = old[i] >> 1, b = old[i + 1] >> 1, l, r;
                fmx1((int32_t)v, (out[i] >> 1) - a, (out[i + 1] >> 1) - b, l, r);
                audio[i] = (a + l) << 1;
                audio[i + 1] = (b + r) << 1;
            }
            fading--;
        } else
            for (int32_t i = 0; i < 64; i++) audio[i] = out[i];
    }
    at = (at + 32) & (RING - 1);
    if (!enabled && !tap && !fading) {
        live = 0;
        limit_gr = 0;
    }
    emac_end(mode);
}
