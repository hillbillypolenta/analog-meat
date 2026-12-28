/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SONIC MAX for the Analog Heat +FX: its two pages, its parameters, and its
 * part of the guard for old presets. The picture is after FLEXMODS'
 * mods/maximizer/maximizer.c.
 *
 * Page 1: process, low contour, where the top starts, output level. Page 2:
 * phase, speed, saturation. The top's start and the speed go in steps; a click
 * takes the next one. */
#include <stdint.h>
#include "ui.h"
#include "log2.h"
#include "smax.h"

#define FULL SMAX_FULL
#define MID SMAX_MID
#define LAST(count) (((count) - 1) << 8)

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t pick(int32_t v, int32_t count) { return clamp(v >> 8, 0, count - 1); }

/* ---- what the knobs say ----------------------------------------------------- */
static void ten_text(void *f, char *p, int32_t n, int32_t v)    /* 0.0 to 10.0, as on the original's panel */
{
    (void)f; (void)n;
    tenths(p, clamp(v, 0, FULL) * 100 / FULL);
}
static void percent_text(void *f, char *p, int32_t n, int32_t v)
{
    (void)f; (void)n;
    cat(num(p, clamp(v, 0, FULL) * 100 / FULL), "%");
}
static void out_text(void *f, char *p, int32_t n, int32_t v)
{
    int32_t d = clamp((v - MID) * 120 / 0x3f00, -120, 120);
    (void)f; (void)n;
    cat(tenths(cat(p, d > 0 ? "+" : ""), d), "dB");
}
static void corner_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const t[CORNERS] = { "1.2kHz", "2.4kHz", "4.8kHz" };
    (void)f; (void)n;
    cat(p, t[pick(v, CORNERS)]);
}
static void speed_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const t[SPEEDS] = { "Slow", "Mid", "Fast" };
    (void)f; (void)n;
    cat(p, t[pick(v, SPEEDS)]);
}
/* A list of three as a dial: 112 is a plain one. */
static void list_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    uint32_t *k = KNOB(112);
    (void)f; (void)n;
    ((draw_fn)k[K_DRAW + 3])(&k[K_DRAW], 0, pick(v, 3) * FULL / 2, bmp, x, y);
}

/* ---- the parameters --------------------------------------------------------- */
/* 112: make-up gain (plain); 113: ratio (a list's steps); 71 and 125 as for
 * G-EQ's gains */
static const struct param list[] = {
    { ID_PRC, 112, 112, 0, 3, FULL, 0x3300, ten_text, 0, { "Process", "Process", "Prc" }, { "PROCESS", "PRC" } },
    { ID_LOW, 112, 112, 0, 3, FULL, 0x2600, ten_text, 0, { "Low Contour", "LowContr", "Low" }, { "LOW CONTOUR", "LOW" } },
    { ID_XOV, 112, 113, 0, 2, LAST(CORNERS), 0, corner_text, list_icon, { "Top From", "Top From", "From" }, { "TOP FROM", "FROM" } },
    { ID_OUT, 71, 125, 1, 0, FULL, MID, out_text, 0, { "Output Level", "Out Lev", "Out" }, { "OUTPUT LEVEL", "OUT" } },
    { ID_PHS, 112, 112, 0, 3, FULL, 0, percent_text, 0, { "Phase", "Phase", "Phase" }, { "PHASE", "PHASE" } },
    { ID_SPD, 112, 113, 0, 2, LAST(SPEEDS), 0x100, speed_text, list_icon, { "Speed", "Speed", "Speed" }, { "SPEED", "SPEED" } },
    { ID_SAT, 112, 112, 0, 3, FULL, 0, percent_text, 0, { "Saturation", "Satur.", "Sat" }, { "SATURATION", "SAT" } },
};
#define LIST (int32_t)(sizeof list / sizeof *list)

/* A preset from before SONIC MAX: its defaults, off, and nothing modulating it. */
void smax_defaults(void *kit)
{
    KIT_WORD(kit, WORD(ID_LEFT)) = 0;
    ui_reset(kit, list, LIST, SMAX_FX);
}

void smax_init(void)
{
    ui_params(list, LIST, "Sonic Max", "SMAX");
    /* With no stored state to load, the OS has already filled in the preset
     * from delay's defaults. Its 0x2000 here is no corner of ours. */
    if (KIT_WORD(os_kit_data, WORD(ID_XOV)) > LAST(CORNERS)) {
        smax_defaults(os_kit_data);
        ui_send(list, LIST);
    }
}

/* ---- the pages -------------------------------------------------------------- */
/* Between the title and the knobs, y 31 to 55. Left the response as it is right
 * now, 20 Hz to 20 kHz: the top rises and falls as the process works. Under it
 * each band's level, -48 to 0 dB. Right the same two gains in figures. */
enum { ZERO = 38, WIDE = 84, LOW_X = 25, TEXT_X = 107 };
static const uint8_t top_x[CORNERS] = { 50, 58, 67 };

static void dot(void *bmp, int32_t x, int32_t y) { os_fill(bmp, x, y, x, y, 1); }
static int32_t tenths_of(int32_t log2) { return log2 / 1089; }     /* Q16 -> tenths of a dB */
/* A shelf: 0 to 16 sixteenths of it over an octave to either side. */
static int32_t share(int32_t d) { return clamp(d + 8, 0, 16); }

static void gain_text(void *bmp, int32_t y, const char *name, int32_t db)
{
    char text[16];
    tenths(cat(text, db > 0 ? "+" : ""), db);
    os_text(bmp, OS_SMALL, TEXT_X, y + 6, 2, name);
    os_text(bmp, OS_SMALL, TEXT_X, y, 2, text);
}

void smax_draw(page *p, void *bmp)
{
    if (os_draw_busy(p, bmp)) return;
    PAGE_LINKS(p) = 0;
    os_draw_knobs(p, bmp);

    int32_t top = tenths_of(smax_top), bottom = tenths_of(smax_bottom), last = 0;
    int32_t from = top_x[pick(os_get(os_kit(), ID_XOV), CORNERS)];

    for (int32_t x = 0; x < WIDE; x += 3) dot(bmp, x, ZERO);
    for (int32_t x = 0; x < WIDE; x++) {
        int32_t db = (bottom * share(LOW_X - x) + top * share(x - from)) / 16;
        int32_t y = ZERO + clamp(db * 16 / 120, 0, 17), a = y, b = y;
        if (x && last < y) a = last + 1;
        if (x && last > y) b = last - 1;
        os_fill(bmp, x, a, x, b, 1);
        last = y;
    }
    const int32_t edge[4] = { 0, LOW_X, from, WIDE };
    for (int32_t b = 0; b < 3; b++) {
        /* Q28 without the EMAC: the bend of log2q is left out, half a dB */
        uint32_t v = (uint32_t)smax_level[b];
        int32_t n = v ? 31 - __builtin_clz(v) : 0, wide = edge[b + 1] - edge[b] - 2;
        int32_t log2 = v ? ((n - 28) << 16) + (int32_t)(((v << (31 - n)) >> 15) & 0xffff) : -(28 << 16);
        int32_t full = clamp((tenths_of(log2 - REFERENCE) + 480) * wide / 480, 0, wide);
        os_fill(bmp, edge[b], 32, edge[b] + wide, 32, 1);
        if (full) os_fill(bmp, edge[b], 31, edge[b] + full, 33, 1);
    }
    gain_text(bmp, 44, "TOP", top);
    gain_text(bmp, 31, "LOW", bottom);
    os_draw_off(p, bmp);
}

static int32_t steps(uint32_t id) { return id == ID_XOV ? CORNERS : id == ID_SPD ? SPEEDS : 0; }

int32_t smax_turn(page *p, event *e) { return ui_turn(p, e, steps); }
int32_t smax_turn_base(char *p, event *e) { return ui_turn((page *)(p - 4), e, steps); }
int32_t smax_key(page *p, event *e) { return ui_next(p, e, steps); }
