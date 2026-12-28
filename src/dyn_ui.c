/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The dynamic EQ for the Analog Heat +FX: its page, its parameters, and its
 * part of the guard for old presets.
 *
 * One page: FREQ, WIDTH, THR and RANGE. Click THR to change it into SPEED and
 * back. */
#include <stdint.h>
#include "ui.h"
#include "limit.h"
#include "dyn.h"
#include "geq_tables.h"

#define FULL DYN_FULL
#define MID DYN_MID
#define clamp dyn_clamp

/* ---- what the knobs say ----------------------------------------------------- */
static int32_t tenths_of(int32_t log2) { return (log2 + (log2 < 0 ? -544 : 544)) / 1089; }
static void freq_text(void *o, char *p, int32_t n, int32_t v)
{
    int32_t f = eq_hz[dyn_pos(v) >> 8];
    (void)o; (void)n;
    if (f < 1000) { cat(num(p, f), "Hz"); return; }
    p = cat(num(p, f / 1000), ".");
    if (f < 10000) p = num(num(p, f / 100 % 10), f / 10 % 10);
    else p = num(p, f / 100 % 10);
    cat(p, "kHz");
}
/* octaves, to a tenth from 1 up: 2^(x / 8) of 0.25 to 4 */
static void width_text(void *o, char *p, int32_t n, int32_t v)
{
    static const uint16_t eighth[9] = { 1000, 1091, 1189, 1297, 1414, 1542, 1682, 1834, 2000 };
    int32_t w = dyn_octaves(v) + (2 << 16), i = (w >> 13) & 7;
    int32_t h = eighth[i] + (eighth[i + 1] - eighth[i]) * (w & 8191) / 8192;
    (void)o; (void)n;
    h = ((h << (w >> 16)) / 4 + 5) / 10;
    if (h >= 100) { cat(tenths(p, (h + 5) / 10), "oct"); return; }
    p = cat(p, ".");
    cat(num(num(p, h / 10), h % 10), "oct");
}
static void thr_text(void *o, char *p, int32_t n, int32_t v)
{
    (void)o; (void)n;
    cat(tenths(p, tenths_of(dyn_thr(v))), "dB");
}
static void range_text(void *o, char *p, int32_t n, int32_t v)
{
    int32_t d = tenths_of(dyn_range(v));
    (void)o; (void)n;
    cat(tenths(cat(p, d > 0 ? "+" : ""), d), "dB");
}
static void speed_text(void *o, char *p, int32_t n, int32_t v)     /* attack / release, ms */
{
    static const char *const name[DYN_SPEEDS] = { "0.5/40", "2/80", "5/150", "15/300", "40/600" };
    (void)o; (void)n;
    cat(p, name[clamp(v >> 8, 0, DYN_SPEEDS - 1)]);
}
static void speed_icon(void *o, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    uint32_t *k = KNOB(112);                    /* a plain dial over the whole list */
    (void)o; (void)n;
    ((draw_fn)k[K_DRAW + 3])(&k[K_DRAW], 0, clamp(v >> 8, 0, DYN_SPEEDS - 1) * FULL / (DYN_SPEEDS - 1), bmp, x, y);
}

/* ---- the parameters --------------------------------------------------------- */
/* Borrowed as for SONIC MAX and the width control. FREQ 3 kHz. */
static const struct param list[] = {
    { ID_DFREQ, 125, 125, 0, 3, FULL, 0x5d00, freq_text, 0, { "Frequency", "Freq", "Freq" }, { "FREQUENCY", "FREQ" } },
    { ID_DWIDTH, 125, 125, 0, 3, FULL, MID, width_text, 0, { "Width", "Width", "Width" }, { "WIDTH", "WIDTH" } },
    { ID_DTHR, 125, 125, 0, 3, FULL, FULL, thr_text, 0, { "Threshold", "Thresh", "Thr" }, { "THRESHOLD", "THR" } },
    { ID_DRANGE, 71, 125, 1, 0, FULL, 0x2000, range_text, 0, { "Range", "Range", "Range" }, { "RANGE", "RANGE" } },
    { ID_DSPEED, 112, 113, 0, 2, (DYN_SPEEDS - 1) << 8, 0x200, speed_text, speed_icon, { "Speed A/R ms", "Speed", "Speed" }, { "SPEED A/R MS", "SPEED" } },
};
#define LIST (int32_t)(sizeof list / sizeof *list)

/* A preset from before the dynamic EQ: its defaults, off, and nothing modulating it. */
void dyn_defaults(void *kit) { ui_reset(kit, list, LIST, DYN_FX); }

/* Before the limiter's init function, see below. */
void dyn_init(void)
{
    ui_params(list, LIST, "Dynamic EQ", "DYN");
    /* With no stored state to load, the OS has already filled in the preset
     * from the removed effects' defaults: see trans_init(). */
    if (KIT_WORD(os_kit_data, WORD(ID_REL)) > (RELEASES - 1) << 8
        || KIT_WORD(os_kit_data, WORD(ID_LOOK)) > (LOOKS - 1) << 8) {
        dyn_defaults(os_kit_data);
        ui_send(list, LIST);
    }
}

/* ---- the page --------------------------------------------------------------- */
/* Between the title and the knobs, y 31 to 55. Left the band from 20 Hz to
 * 20 kHz, a pixel a dB: dots at full RANGE, a line for what it does now. Right
 * the level in the band, to set THR by, and the gain now. */
enum { ZERO = 43, HIGH = 12, WIDE = 84, TEXT_X = 107, HOLD = 20 };
static int32_t loudest = DYN_QUIET, since;                  /* log2 Q16, draws */

static void number(void *bmp, int32_t y, const char *name, const char *text)
{
    os_text(bmp, OS_SMALL, TEXT_X, y + 6, 2, name);
    os_text(bmp, OS_SMALL, TEXT_X, y, 2, text);
}

void dyn_draw(page *p, void *bmp)
{
    int32_t level = dyn_level, now = tenths_of(dyn_gain), last = 0;
    char text[16];

    dyn_level = DYN_QUIET;
    if (level >= loudest || ++since > HOLD) { loudest = level; since = 0; }
    if (os_draw_busy(p, bmp)) return;
    PAGE_LINKS(p) = 0;
    os_draw_knobs(p, bmp);

    void *kit = os_kit();
    int32_t full = tenths_of(dyn_range(os_get(kit, ID_DRANGE)));
    int32_t middle = dyn_pos(os_get(kit, ID_DFREQ)) >> 8;
    /* The bell is near enough gain / (1 + (2 d / width)^2). WIDTH in table
     * steps, 25.6 to an octave: 2^(x / 8) again, from 1/4 octave. */
    static const uint8_t eighth[8] = { 64, 70, 76, 83, 91, 99, 108, 117 };
    int32_t w = dyn_octaves(os_get(kit, ID_DWIDTH)) + (2 << 16);
    int32_t wide = (eighth[(w >> 13) & 7] << (w >> 16)) / 10;                    /* halves */
    for (int32_t x = 0; x < WIDE; x++) {
        int32_t d = (x * 255 / (WIDE - 1) - middle) * 4, z = d * 16 / wide;       /* Q4 */
        z = 256 + clamp(z * z, 0, 1 << 20);
        int32_t dot = full * 256 / z, y = now * 256 / z;
        dot = ZERO + clamp((dot + (dot < 0 ? -5 : 5)) / 10, -HIGH, HIGH);
        y = ZERO + clamp((y + (y < 0 ? -5 : 5)) / 10, -HIGH, HIGH);
        if (!(x & 1)) os_fill(bmp, x, dot, x, dot, 1);
        int32_t from = x && last < y ? last + 1 : y, to = x && last > y ? last - 1 : y;
        os_fill(bmp, x, from, x, to, 1);
        last = y;
    }
    if (loudest > DB(-75)) tenths(text, tenths_of(loudest));
    else cat(text, "--");
    number(bmp, 44, "BAND", text);
    tenths(cat(text, now > 0 ? "+" : ""), now);
    number(bmp, 31, "GAIN", text);
    os_draw_off(p, bmp);
}

static int32_t clicks(uint32_t id) { return id == ID_DTHR || id == ID_DSPEED; }

int32_t dyn_turn(page *p, event *e) { return ui_turn(p, e, clicks); }
/* Turns arrive through the page's second base class, 4 bytes in. */
int32_t dyn_turn_base(char *p, event *e) { return dyn_turn((page *)(p - 4), e); }

int32_t dyn_key(page *p, event *e)
{
    int32_t v, click = ui_click(p, e, clicks, &v), done = os_page_key(p, e);
    if (click) {
        int32_t knob = EVENT_KEY(e) - KEY_KNOB1;
        uint32_t *id = &PAGE_IDS(p)[knob];
        if (v != os_get(os_kit(), *id)) os_set(os_kit(), *id, v, 1, 1);
        *id = *id == ID_DTHR ? ID_DSPEED : ID_DTHR;
        ui_clicked(p, knob);
    }
    return done;
}
