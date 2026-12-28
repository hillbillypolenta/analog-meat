/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The meters for the Analog Heat +FX: the two screens and the way to them.
 *
 * Hold YES for the spectrum, NO for the loudness, from any page. There a tap
 * on YES changes between the two, one on NO goes back, and pushing any of the
 * four knobs starts the integrated figures again.
 *
 * The screens are not pages of the OS: they are drawn instead of its pages,
 * and get the keys before them. The page below stays as it was. */
#include <stdint.h>
#include "ui.h"
#include "meter.h"

extern volatile uint32_t meter_in;              /* blocks copied, meter_hooks.s */

enum { NONE, SPECTRUM, LOUDNESS };
#define os_ui_key    FN(0x4007f6be, void, void *, event *)      /* the screen manager, event */
#define os_ui_turn   FN(0x4007f734, void, void *, event *)
#define os_ui_dirty  FN(0x4006e524, int8_t, void *)             /* its pages: to be drawn? */
#define os_ui_redraw FN(0x4006e52e, void, void *)
#define os_ui_draw   FN(0x4006e55a, void, void *, void *)
#define os_clear     FN(0x40068248, void, void *, int32_t, int32_t)
#define UI_PAGES(m)  (((void **)(m))[8])
#define UI_AWAY(m)   (((int32_t *)(m))[65])     /* counts up to the dimmed display and the screen saver */
#define OS_BIG       ((void *)0x404e6af8)       /* a font 10 high */
enum { RIGHT = 4, CENTRE = 2 };                 /* os_text */

static int32_t screen;
static uint32_t heard, still;                   /* blocks so far; pictures without a new one */
static void *manager;
static int32_t since;                          /* meter.spectra when the spectrum came up */

/* ---- keys ------------------------------------------------------------------- */
/* A press of YES or NO waits until we know whether it is a long one. The OS
 * gets it when the key is released, or when anything else happens before. */
/* The OS itself holds a press of these two back, for YES + NO, until the key
 * is released or 0.37 s have gone by. So this makes about 0.8 s, long enough
 * to hold NO and then click a knob. */
#define LONG MS(400)
static struct { int32_t key; uint32_t at; void *m; uint32_t event[6]; } waiting;
static uint32_t ours_at;
static int32_t ours, spent;                     /* pressed on our screens; done, wait for its release */

static void open(void *m, int32_t which)
{
    manager = m;
    screen = which;
    if (which == SPECTRUM && !meter_spectrum) since = meter.spectra;
    meter_spectrum = which == SPECTRUM;
    if (which == NONE) os_ui_redraw(UI_PAGES(m));
}

static void deliver(void)
{
    if (!waiting.key) return;
    waiting.key = 0;
    os_ui_key(waiting.m, (event *)waiting.event);
}

static void on_ours(void *m, int32_t key, int32_t flags)
{
    int32_t first = (flags & PRESS) && !(flags & REPEAT);
    if (key >= KEY_KNOB1 && key < KEY_KNOB1 + KNOBS) {
        if (first) meter_reset = 1;
    } else if (key == KEY_YES || key == KEY_NO) {
        if (first) { ours = key; ours_at = TIMER; }
        else if ((flags & REPEAT) && TIMER - ours_at < LONG) return;
        else if (ours == key) {
            ours = 0;
            if (flags & REPEAT) {
                spent = key;
                open(m, key == KEY_YES ? SPECTRUM : LOUDNESS);
            } else open(m, key == KEY_NO ? NONE : screen == SPECTRUM ? LOUDNESS : SPECTRUM);
        }
    }
}

void meter_key(void *m, event *e)
{
    int32_t key = EVENT_KEY(e), flags = EVENT_FLAGS(e);

    if (spent == key) {
        UI_AWAY(m) = 0;
        if ((flags & PRESS) && (flags & REPEAT)) return;
        spent = 0;
        if (!(flags & PRESS)) return;
    }
    if (screen) {
        UI_AWAY(m) = 0;
        if (key == KEY_MAIN || key == KEY_YES || key == KEY_NO || key >= KEY_KNOB1) {
            on_ours(m, key, flags);
            return;
        }
        /* FX, HEAT, MOD and the button beside them have pages of their own. The
         * other buttons (on/off, filter type) work with our screen up. */
        if ((flags & PRESS) && !(flags & REPEAT) && (key == 1 || (key >= 9 && key <= 11))) open(m, NONE);
        os_ui_key(m, e);
        return;
    }
    if (waiting.key == key && (flags & REPEAT)) {
        if (TIMER - waiting.at < LONG) return;
        waiting.key = 0;
        spent = key;
        open(m, key == KEY_YES ? SPECTRUM : LOUDNESS);
        return;
    }
    if ((key == KEY_YES || key == KEY_NO) && (flags & PRESS) && !(flags & REPEAT)
        && !waiting.key && !os_key_held(KEY_YES + KEY_NO - key)) {
        for (int32_t i = 0; i < 6; i++) waiting.event[i] = ((uint32_t *)e)[i];
        waiting.key = key;
        waiting.at = TIMER;
        waiting.m = m;
        UI_AWAY(m) = 0;
        return;
    }
    deliver();
    os_ui_key(m, e);
}

/* The main encoder and the four knobs do nothing on our screens. */
void meter_turn(void *m, event *e)
{
    int32_t which = TURN_KNOB(e) + 3;
    if (screen && (which == 1 || which >= 3)) { UI_AWAY(m) = 0; return; }
    deliver();
    os_ui_turn(m, e);
}

/* ---- drawing ---------------------------------------------------------------- */
static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t tenths_of(int32_t log2) { return (log2 + (log2 < 0 ? -544 : 544)) / 1089; }

static void title(void *bmp, const char *name, const char *right)
{
    uint32_t wide = ((uint32_t *)bmp)[3], *column = (uint32_t *)((uint32_t *)bmp)[4];
    os_text(bmp, OS_SMALL, 2, 58, 0, name);
    os_text(bmp, OS_SMALL, 126, 58, RIGHT, right);
    for (int32_t x = 0; x < 128; x++) column[x * wide + 1] ^= 0x7f;     /* the top 7 rows */
}

static void level(char *p, int32_t v)
{
    if (v < -(16 << 16)) cat(p, "--");
    else tenths(p, tenths_of(v));
}
static void row(void *bmp, int32_t y, const char *name, const char *text)
{
    os_text(bmp, OS_SMALL, 72, y, 0, name);
    os_text(bmp, OS_SMALL, 126, y, RIGHT, text);
}

static uint32_t root(uint32_t v)                /* square root, rounded down */
{
    uint32_t r = 0;
    for (uint32_t bit = 1 << 15; bit; bit >>= 1)
        if ((r + bit) * (r + bit) <= v) r += bit;
    return r;
}
static int32_t correlation(void)                /* -100 to 100 */
{
    int32_t both = meter.both, left = meter.left, right = meter.right;
    if (left < 64 || right < 64) return 0;
    while ((left | right) >= 1 << 15) { left >>= 1; right >>= 1; both /= 2; }
    if (!left || !right) return 0;
    return clamp(both * 100 / (int32_t)root((uint32_t)left * (uint32_t)right), -100, 100);
}

/* Left the last 60 seconds, 24 dB high, with the target as a line in the middle and dots
 * every 6 dB; next to it the loudness now. */
enum { WIDE = 60, BOTTOM = 8, HIGH = 46, TARGET = -140 };       /* tenths of a dB */
static int32_t height(int32_t log2)
{
    return BOTTOM + clamp((tenths_of(log2) - TARGET + 120) * HIGH / 240, 0, HIGH);
}
static void loudness(void *bmp)
{
    char text[32], *p = text;
    int32_t now = meter.seconds, hours = now / 3600, minutes = now / 60 % 60, target = height(TARGET * 1089);
    int32_t loud = meter.integrated, top = meter.loudest, c = still > 3 ? 0 : correlation();
    int32_t moment = still > 3 ? METER_NONE : meter.momentary;

    if (hours) p = cat(num(p, hours), minutes < 10 ? ":0" : ":");
    cat(num(cat(num(p, minutes), now % 60 < 10 ? ":0" : ":"), now % 60), "");
    title(bmp, "LOUDNESS", text);

    for (int32_t d = -120; d <= 120; d += 60)
        for (int32_t x = 0; x < WIDE; x += 4) {
            int32_t y = height((TARGET + d) * 1089);
            os_fill(bmp, x, y, x, y, 1);
        }
    os_fill(bmp, 0, target, WIDE - 1, target, 1);
    for (int32_t x = 0; x < WIDE; x++) {
        int32_t second = now - WIDE + x, y;
        if (second < 0) continue;
        y = height(meter.history[second % METER_HISTORY] * 256);
        if (y == BOTTOM) continue;
        os_fill(bmp, x, BOTTOM, x, y, 1);
        if (y > target) os_fill(bmp, x, target, x, target, 0);
    }
    os_text(bmp, OS_SMALL, WIDE / 2, 0, CENTRE, "60 S");
    os_fill(bmp, 63, BOTTOM, 67, height(moment), 1);
    if (height(moment) > target) os_fill(bmp, 63, target, 67, target, 0);
    os_text(bmp, OS_SMALL, 66, 0, CENTRE, "M");

    level(text, loud);
    os_text(bmp, OS_SMALL, 72, 47, 0, "INT");
    os_text(bmp, OS_BIG, 126, 45, RIGHT, text);
    level(text, still > 3 ? METER_NONE : meter.shortterm); row(bmp, 37, "SHORT", text);
    level(text, top);             row(bmp, 30, "TR.PEAK", text);
    if (loud == METER_NONE) cat(text, "--");
    else tenths(text, tenths_of(top - loud));
    row(bmp, 23, "PLR", text);
    if (now < 4) cat(text, "--");
    else tenths(text, tenths_of(meter.range));
    row(bmp, 16, "LRA", text);

    int32_t dot = c;
    p = cat(text, c < 0 ? "-" : "+");
    c = c < 0 ? -c : c;
    cat(num(num(cat(num(p, c / 100), "."), c / 10 % 10), c % 10), "");
    row(bmp, 9, "CORR", text);
    os_fill(bmp, 72, 3, 126, 3, 1);
    for (int32_t x = 72; x <= 126; x += 27) os_fill(bmp, x, 1, x, 5, 1);
    c = 99 + dot * 26 / 100;
    os_fill(bmp, c - 1, 1, c + 1, 5, 1);
}

/* 31 bars, a third of an octave each, 54 dB high. They rise at once and fall
 * slowly; a mark stays at the top for a while. */
enum { SPAN = 540, MARK_STAYS = 30, FLOOR = -(12 << 16) };                      /* tenths of a dB; pictures */
static int32_t shown[METER_BANDS], mark[METER_BANDS];
static uint8_t age[METER_BANDS];
static int32_t bar(int32_t log2)
{
    return BOTTOM + clamp((tenths_of(log2) + SPAN) * 47 / SPAN, 0, 47);
}
static void spectrum(void *bmp)
{
    static const char *const names[METER_BANDS] = {
        "20", "25", "31", "40", "50", "63", "80", "100", "125", "160", "200", "250", "315", "400", "500", "630",
        "800", "1k", "1.25k", "1.6k", "2k", "2.5k", "3.15k", "4k", "5k", "6.3k", "8k", "10k", "12.5k", "16k", "20k" };
    char text[16];
    int32_t most = 0, none = meter.spectra - since < 3;     /* the first ones have old sound in them */

    for (int32_t i = 0; i < METER_BANDS; i++) {
        int32_t v = meter.band[i], d;
        if (none) shown[i] = mark[i] = FLOOR;
        if (none || still > 3 || v < FLOOR) v = FLOOR;
        d = v - shown[i];
        shown[i] += d > 0 ? d - d / 4 : d / 5;
        if (shown[i] >= mark[i]) { mark[i] = shown[i]; age[i] = 0; }
        else if (age[i] < MARK_STAYS) age[i]++;
        else mark[i] -= 1 << 14;                                                /* 1.5 dB */
        if (shown[i] > shown[most]) most = i;
    }
    if (shown[most] < -(9 << 16)) cat(text, "--");
    else cat(cat(text, names[most]), "Hz");
    title(bmp, "SPECTRUM", text);
    for (int32_t d = -120; d > -SPAN; d -= 120)
        for (int32_t x = 1; x < 128; x += 4) os_fill(bmp, x, bar(d * 1089), x, bar(d * 1089), 1);
    for (int32_t i = 0; i < METER_BANDS; i++) {
        int32_t x = 2 + 4 * i, y = bar(shown[i]);
        if (y > BOTTOM) os_fill(bmp, x, BOTTOM, x + 2, y, 1);
        y = bar(mark[i]);
        if (y > BOTTOM) os_fill(bmp, x, y, x + 2, y, 1);
    }
    os_text(bmp, OS_SMALL, 2 + 4 * 4 + 1, 0, CENTRE, "50");
    os_text(bmp, OS_SMALL, 2 + 4 * 10 + 1, 0, CENTRE, "200");
    os_text(bmp, OS_SMALL, 2 + 4 * 17 + 1, 0, CENTRE, "1k");
    os_text(bmp, OS_SMALL, 2 + 4 * 24 + 1, 0, CENTRE, "5k");
}

/* The screen manager asks 20 times a second whether there is something to
 * draw, and then has its pages draw it. */
int32_t meter_dirty(void *pages) { return screen ? 1 : os_ui_dirty(pages); }

void meter_draw(void *pages, void *bmp)
{
    if (!screen) { os_ui_draw(pages, bmp); return; }
    UI_AWAY(manager) = 0;                       /* someone is looking */
    /* In analog mode there is no digital sound to measure. */
    if (meter_in != heard) still = 0;
    else if (still < 9) still++;
    heard = meter_in;
    os_clear(bmp, 0, 1);
    if (screen == SPECTRUM) spectrum(bmp);
    else loudness(bmp);
}
