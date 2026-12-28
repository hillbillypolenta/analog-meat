/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GLUE for the Analog Heat +FX, the audio part: a bus compressor after the SSL
 * G-series console's, ported from FLEXMODS' mods/glue/glue.c
 * (https://github.com/ceredmeat/FLEXMODS).
 *
 * Both channels get the same gain, so the image stays put. No lookahead and no
 * delay. The gain is worked out for every 4 frames.
 *
 * What differs from the original: the settings are the +FX's own parameters;
 * the gain slides from one group of 4 frames to the next instead of stepping;
 * mix, make-up and on/off glide, so they don't click; dry and wet are one gain,
 * so at rest (no reduction, no make-up) the sound passes bit for bit. */
#include <stdint.h>
#include "emac.h"
#include "log2.h"
#include "glue.h"

#define Q31(x) ((int32_t)((x) * 2147483648.0))
#define WORD(id) ((id) - 16)
/* 1 - exp(-t / tau) for a 12 kHz rate */
static const int32_t attack[ATTACKS] = {        /* .1 .3 1 3 10 30 ms */
    Q31(0.5654018), Q31(0.2425349), Q31(0.0799556), Q31(0.0273956), Q31(0.0082987), Q31(0.0027739)
};
static const int32_t release[RELEASES] = {      /* .1 .3 .6 1.2 s */
    Q31(0.00083299), Q31(0.00027774), Q31(0.00013888), Q31(0.00006944)
};
static const int32_t slope[RATIOS] = { Q31(0.5), Q31(0.75), Q31(0.9) };     /* 1 - 1 / ratio */
static const int32_t highpass[FILTERS] = {      /* 2 pi f / 48000: off, 60, 90, 150 Hz */
    0, Q31(0.0078233), Q31(0.0117119), Q31(0.0194433)
};

volatile int32_t glue_gr = METER_NONE, glue_in = METER_NONE;

static int32_t gr;                              /* the gain reduction, log2, Q24 */
static int32_t low[2];                          /* what the side chain's high-pass takes away */
static int32_t wet, makeup, gain = ONE28;       /* as they are now: Q31, log2 Q16, Q28 */
static int32_t live;

static int32_t clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
/* A list's value. The OS glides `params`, so round. */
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

void glue(int16_t *params, int32_t *audio, int32_t enabled)
{
    if (!live) {
        if (!enabled) return;
        live = 1;
        gr = low[0] = low[1] = wet = makeup = 0;
        gain = ONE28;
    }
    uint32_t mode = emac_begin();
    int32_t p = clamp(params[WORD(ID_THR)], 0, GLUE_FULL);
    /* 0 to 0x7f00 is -40 to 0 dB; the OS may stop just short of the top */
    int32_t threshold = REFERENCE + DB(THR_LOW) + p * 1714 / 128;
    int32_t k = slope[pick(params, ID_RAT, RATIOS)];
    int32_t in = attack[pick(params, ID_ATK, ATTACKS)];
    int32_t rel = pick(params, ID_REL, RELEASES + 1);
    int32_t filter = highpass[pick(params, ID_SCF, FILTERS)];
    int32_t mix = clamp(params[WORD(ID_MIX)], 0, GLUE_FULL);
    int32_t up = clamp(params[WORD(ID_MKP)], 0, GLUE_FULL);
    int32_t loudest = 0, most = 0;

    if (up < 16) up = 0;
    up = up * 1286 / 256;                                   /* to +15 dB */
    mix = mix > GLUE_FULL - 16 ? INT32_MAX : mix < 16 ? 0 : mix * 66052;
    wet = toward(wet, enabled ? mix : 0, 1 << 20);
    makeup = toward(makeup, up, 16);

    for (int32_t g = 0; g < 8; g++, audio += 8) {
        /* how loud it is: the peak of 4 frames, both channels */
        int32_t peak = 0;
        if (filter) {
            int32_t l = low[0], r = low[1];
            for (int32_t i = 0; i < 8; i += 2) {
                int32_t a = (audio[i] >> 1) - l, b = (audio[i + 1] >> 1) - r;
                l += fm(filter, a);
                r += fm(filter, b);
                if (a < 0) a = -a;
                if (b < 0) b = -b;
                if (a > peak) peak = a;
                if (b > peak) peak = b;
            }
            low[0] = l; low[1] = r;
        } else {
            for (int32_t i = 0; i < 8; i++) {
                int32_t a = audio[i] >> 1;
                if (a < 0) a = -a;
                if (a > peak) peak = a;
            }
        }
        if (peak > loudest) loudest = peak;

        /* how much to take off: ratio's share of what is over the threshold,
         * with a soft knee 6 dB wide */
        int32_t over = log2q(peak) - (30 << 16) - threshold, want = 0;
        if (over >= 32768) want = fm(k, over << 8);
        else if (over > -32768) {
            int32_t x = (over + 32768) << 15;
            want = fm(k, fm(x, x) >> 8);                    /* (over + 3 dB)^2 / 12 dB, Q24 */
        }
        /* and how fast */
        int32_t gap = gr - want, a = in;
        if (gap > 0) {
            if (rel < AUTO) a = release[rel];
            else {      /* quick after a short hit, slow when it has been squeezing a while */
                int32_t far = gap >> 8;
                a = 131072 + 25 * (far > 65536 ? 65536 : far);
            }
        }
        gr -= fm(a, gap);
        if (!want && gr < 4096) gr = 0;
        if (gr > most) most = gr;

        int32_t next = ONE28 + fm(wet, pow2(makeup - (gr >> 8)) - ONE28);
        if (gain != ONE28 || next != ONE28) {
            int32_t step = (next - gain) >> 2, v = gain;
            for (int32_t i = 0; i < 8; i += 2) {
                v += step;
                audio[i] = clamp(fm(v, audio[i]), -(1 << 28), (1 << 28) - 1) << 3;
                audio[i + 1] = clamp(fm(v, audio[i + 1]), -(1 << 28), (1 << 28) - 1) << 3;
            }
            gain = next;
        }
    }
    most >>= 8;
    if (most > glue_gr) glue_gr = most;
    loudest = log2q(loudest) - (30 << 16) - REFERENCE;
    if (loudest > glue_in) glue_in = loudest;
    if (!enabled && !wet && gain == ONE28) live = 0;
    emac_end(mode);
}
