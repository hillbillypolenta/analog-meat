/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GLUE for the Analog Heat +FX: its two pages, its parameters, and its part of
 * the guard for old presets. The picture is after FLEXMODS' mods/glue/glue.c.
 *
 * The knobs sit where the stock compressor had them. Page 1: threshold, attack,
 * release, make-up. Page 2: ratio, (none), side-chain high-pass, mix. Attack,
 * release, ratio and high-pass go in steps; a click takes the next one. */
#include <stdint.h>
#include "ui.h"
#include "glue.h"

#define LAST(count) (((count) - 1) << 8)

/* ---- what the knobs say ----------------------------------------------------- */
static const uint8_t ratios[RATIOS] = { 2, 4, 10 };

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t pick(int32_t v, int32_t count) { return clamp(v >> 8, 0, count - 1); }
static int32_t threshold_db(int32_t v) { return clamp(v, 0, GLUE_FULL) * (THR_RANGE * 10) / GLUE_FULL + THR_LOW * 10; }  /* tenths */
static int32_t makeup_db(int32_t v) { return clamp(v, 0, GLUE_FULL) * 150 / GLUE_FULL; }

static void thr_text(void *f, char *p, int32_t n, int32_t v)
{
    int32_t d = threshold_db(v);
    (void)f; (void)n;
    cat(tenths(cat(p, d > 0 ? "+" : ""), d), "dB");
}
static void mkp_text(void *f, char *p, int32_t n, int32_t v)
{
    int32_t d = makeup_db(v);
    (void)f; (void)n;
    cat(tenths(cat(p, d ? "+" : ""), d), "dB");
}
static void atk_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const t[ATTACKS] = { "0.1ms", "0.3ms", "1ms", "3ms", "10ms", "30ms" };
    (void)f; (void)n;
    cat(p, t[pick(v, ATTACKS)]);
}
static void rel_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const t[RELEASES + 1] = { "0.1s", "0.3s", "0.6s", "1.2s", "Auto" };
    (void)f; (void)n;
    cat(p, t[pick(v, RELEASES + 1)]);
}
static void rat_text(void *f, char *p, int32_t n, int32_t v)
{
    (void)f; (void)n;
    cat(num(p, ratios[pick(v, RATIOS)]), ":1");
}
static void scf_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const t[FILTERS] = { "Off", "60Hz", "90Hz", "150Hz" };
    (void)f; (void)n;
    cat(p, t[pick(v, FILTERS)]);
}
static void mix_text(void *f, char *p, int32_t n, int32_t v)
{
    (void)f; (void)n;
    cat(num(p, clamp(v, 0, GLUE_FULL) * 100 / GLUE_FULL), "%");
}

/* The stock compressor's little pictures, kept from before our parameters take
 * its place (glue_init), and drawn as they'd be where our step would be. */
static uint32_t icons[8][4];                    /* std::functions, by id - GLUE_ID */
static void stock_icon(int32_t id, int32_t v, void *bmp, int32_t x, int32_t y)
{
    uint32_t *f = icons[id - GLUE_ID];
    ((draw_fn)f[3])(f, 0, v, bmp, x, y);
}
static void atk_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    (void)f; (void)n;
    stock_icon(ID_ATK, pick(v, ATTACKS) * GLUE_FULL / (ATTACKS - 1), bmp, x, y);
}
static void rel_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    (void)f; (void)n;
    stock_icon(ID_REL, pick(v, RELEASES + 1) * GLUE_FULL / RELEASES, bmp, x, y);
}
static void rat_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    static const uint8_t at[RATIOS] = { 1, 3, 6 };          /* of 1.5 2 3 4 6 8 16 20 */
    (void)f; (void)n;
    stock_icon(ID_RAT, at[pick(v, RATIOS)] << 8, bmp, x, y);
}
static void scf_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    (void)f; (void)n;                                       /* its middle is off */
    stock_icon(ID_SCF, 0x4000 + pick(v, FILTERS) * 0x3f00 / (FILTERS - 1), bmp, x, y);
}

/* ---- the parameters --------------------------------------------------------- */
static const struct param list[] = {
    { ID_THR, 109, 109, 0, 3, GLUE_FULL, 0x3f80, thr_text, 0, { "Threshold", "Thrshold", "Thr" }, { "THRESHOLD", "THR" } },
    { ID_ATK, 110, 113, 0, 2, LAST(ATTACKS), 0x400, atk_text, atk_icon, { "Attack Time", "Attack", "Atk" }, { "ATTACK TIME", "ATK" } },
    { ID_REL, 111, 113, 0, 2, LAST(RELEASES + 1), AUTO << 8, rel_text, rel_icon, { "Release Time", "Release", "Rel" }, { "RELEASE TIME", "REL" } },
    { ID_MKP, 112, 112, 0, 3, GLUE_FULL, 0, mkp_text, 0, { "Makeup Gain", "MU Gain", "MUP" }, { "MAKEUP GAIN", "MUP" } },
    { ID_RAT, 113, 113, 0, 2, LAST(RATIOS), 0, rat_text, rat_icon, { "Ratio", "Ratio", "Ratio" }, { "RATIO", "RATIO" } },
    { ID_SCF, 115, 113, 0, 2, LAST(FILTERS), 0, scf_text, scf_icon, { "Sidechain HPF", "SC HPF", "SC HPF" }, { "SIDECHAIN HPF", "SC HPF" } },
    { ID_MIX, 116, 116, 0, 3, GLUE_FULL, GLUE_FULL, mix_text, 0, { "Dry/Wet Mix", "Mix", "Mix" }, { "DRY/WET MIX", "MIX" } },
};
#define LIST (int32_t)(sizeof list / sizeof *list)

/* A preset from before GLUE: its defaults, off, and nothing modulating it. Its
 * stock compressor settings would mean something else here. */
void glue_defaults(void *kit)
{
    KIT_WORD(kit, WORD(ID_NONE)) = 0;
    ui_reset(kit, list, LIST, GLUE_FX);
}

/* A preset from a trial build, with GLUE in slot 4: move its settings, and what
 * modulates them, here. GLUE keeps its place in the chain; the stock compressor
 * leaves an empty slot, off. */
void glue_move(void *kit)
{
    int32_t ours = 0, theirs = 0;
    for (int32_t i = 0; i < 8; i++) {
        int32_t v = KIT_WORD(kit, WORD(TRIAL_ID) + i);
        KIT_WORD(kit, WORD(GLUE_ID) + i) = i ? v : clamp(v + TRIAL_THR, 0, GLUE_FULL);
        KIT_WORD(kit, WORD(TRIAL_ID) + i) = 0;
        if (KIT_ORDER(kit)[i] == TRIAL_FX) ours = i;
        if (KIT_ORDER(kit)[i] == GLUE_FX) theirs = i;
    }
    KIT_ORDER(kit)[ours] = GLUE_FX;
    KIT_ORDER(kit)[theirs] = TRIAL_FX;
    KIT_ON(kit) &= ~(1 << theirs);
    ui_retarget(kit, WORD(GLUE_ID), 8, -1);
    ui_retarget(kit, WORD(TRIAL_ID), 8, WORD(GLUE_ID));
}

void glue_init(void)
{
    for (int32_t i = 0; i < 8; i++)
        for (int32_t j = 0; j < 4; j++) icons[i][j] = KNOB(GLUE_ID + i)[K_DRAW + j];
    ui_params(list, LIST, "Glue", "GLUE");
    /* With no stored state to load, the OS has already filled in the preset
     * from the stock compressor's defaults. Its 0x4000 here is no filter of ours. */
    if (KIT_WORD(os_kit_data, WORD(ID_SCF)) > LAST(FILTERS)) {
        glue_defaults(os_kit_data);
        ui_send(list, LIST);
        os_to_audio(WORD_ON, KIT_ON(os_kit_data));          /* the compressor starts on */
    }
}

/* ---- the pages -------------------------------------------------------------- */
/* Between the title and the knobs, y 31 to 55. The OS draws the page in view 20
 * times a second. Left a needle, 0 to 20 dB of gain reduction from right to
 * left; then the number; right what comes out for what goes in, -42 to +6 dB, and
 * a dot for the sound right now. */
static const int8_t arc[21][2] = {
    { 19, 11 }, { 18, 13 }, { 16, 15 }, { 15, 16 }, { 13, 18 }, { 11, 19 }, { 9, 20 },
    { 7, 21 }, { 5, 22 }, { 2, 22 }, { 0, 22 }, { -2, 22 }, { -5, 22 }, { -7, 21 },
    { -9, 20 }, { -11, 19 }, { -13, 18 }, { -15, 16 }, { -16, 15 }, { -18, 13 }, { -19, 11 },
};
enum { PIVOT_X = 24, BOTTOM = 31, CURVE_X = 78, CURVE_W = 47, CURVE_H = 23, TEXT_X = 62,
       CURVE_LOW = -420, CURVE_SPAN = 480 };                 /* tenths of a dB */

static void dot(void *bmp, int32_t x, int32_t y) { os_fill(bmp, x, y, x, y, 1); }
static int32_t tenths_of(int32_t log2) { return log2 / 1089; }     /* Q16 -> tenths of a dB */
static int32_t curve_y(int32_t db) { return BOTTOM + clamp((db - CURVE_LOW) * CURVE_H / CURVE_SPAN, 0, CURVE_H); }

void glue_draw(page *p, void *bmp)
{
    void *kit;
    char text[16];
    int32_t gr = glue_gr, in = glue_in, last = -1;

    glue_gr = glue_in = METER_NONE;
    if (os_draw_busy(p, bmp)) return;
    PAGE_LINKS(p) = 0;
    os_draw_knobs(p, bmp);
    kit = os_kit();
    int32_t threshold = threshold_db(os_get(kit, ID_THR)), makeup = makeup_db(os_get(kit, ID_MKP));
    int32_t ratio = ratios[pick(os_get(kit, ID_RAT), RATIOS)];
    int32_t mix = clamp(os_get(kit, ID_MIX), 0, GLUE_FULL) >> 8;    /* to 127 */
    gr = gr < 0 ? 0 : tenths_of(gr);

    /* the needle */
    for (int32_t i = 0; i <= 20; i++) {
        dot(bmp, PIVOT_X + arc[i][0], BOTTOM + arc[i][1]);
        if (!(i % 5)) dot(bmp, PIVOT_X + arc[i][0] * 9 / 10, BOTTOM + arc[i][1] * 9 / 10);
    }
    int32_t n = clamp((gr + 5) / 10, 0, 20);
    for (int32_t i = 0; i < 20; i++) dot(bmp, PIVOT_X + arc[n][0] * i / 22, BOTTOM + arc[n][1] * i / 22);
    os_fill(bmp, PIVOT_X - 1, BOTTOM, PIVOT_X + 1, BOTTOM + 1, 1);

    /* the number */
    tenths(text, -gr);
    os_text(bmp, OS_SMALL, TEXT_X, 47, 2, "GR");
    os_text(bmp, OS_SMALL, TEXT_X, 39, 2, text);
    os_text(bmp, OS_SMALL, TEXT_X, 31, 2, "dB");

    /* the curve. Mixing in the dry sound is drawn as less reduction: close. */
    for (int32_t x = 0; x <= CURVE_W; x += 3) dot(bmp, CURVE_X + x, BOTTOM + x * CURVE_H / CURVE_W);
    for (int32_t x = 0; x <= CURVE_W; x++) {
        int32_t db = x * CURVE_SPAN / CURVE_W + CURVE_LOW, over = db - threshold;
        int32_t y = curve_y(db + (makeup - (over > 0 ? over - over / ratio : 0)) * mix / 127);
        int32_t from = last < 0 || last == y ? y : last < y ? last + 1 : last - 1;
        os_fill(bmp, CURVE_X + x, from < y ? from : y, CURVE_X + x, from < y ? y : from, 1);
        last = y;
    }
    int32_t level = tenths_of(in);
    if (level > CURVE_LOW) {
        int32_t x = CURVE_X + clamp((level - CURVE_LOW) * CURVE_W / CURVE_SPAN, 0, CURVE_W);
        int32_t y = curve_y(level + (makeup - gr) * mix / 127);
        os_fill(bmp, x - 2, y - 2, x + 2, y + 2, 0);
        os_fill(bmp, x - 1, y - 1, x + 1, y + 1, 1);
    }
    os_draw_off(p, bmp);
}

static int32_t steps(uint32_t id)               /* how many a list has, or 0 */
{
    return id == ID_ATK ? ATTACKS : id == ID_REL ? RELEASES + 1 : id == ID_RAT ? RATIOS
         : id == ID_SCF ? FILTERS : 0;
}

int32_t glue_turn(page *p, event *e) { return ui_turn(p, e, steps); }
int32_t glue_turn_base(char *p, event *e) { return ui_turn((page *)(p - 4), e, steps); }

int32_t glue_key(page *p, event *e) { return ui_next(p, e, steps); }
