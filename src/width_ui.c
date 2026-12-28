/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The width control for the Analog Heat +FX: its page, its parameters, and its
 * part of the guard for old presets.
 *
 * One page: below which frequency the bass is mono, the width of the mids and
 * of the highs, and where these two meet. MONO and SPLIT go in steps; a click
 * takes the next one. */
#include <stdint.h>
#include "ui.h"
#include "width.h"

#define FULL WIDTH_FULL
#define MID WIDTH_MID
#define LAST(count) (((count) - 1) << 8)

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t pick(int32_t v, int32_t count) { return clamp(v >> 8, 0, count - 1); }
static int32_t percent(int32_t v)               /* 0 to 200 */
{
    v = clamp(v, 0, FULL) - MID;
    return 100 + (v > 0 ? (v * 100 + (FULL - MID) / 2) / (FULL - MID) : (v * 100 - MID / 2) / MID);
}

/* ---- what the knobs say ----------------------------------------------------- */
static void mono_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const t[MONOS] = { "Off", "60Hz", "90Hz", "120Hz", "150Hz", "200Hz", "250Hz" };
    (void)f; (void)n;
    cat(p, t[pick(v, MONOS)]);
}
static void width_text(void *f, char *p, int32_t n, int32_t v)
{
    (void)f; (void)n;
    cat(num(p, percent(v)), "%");
}
static void split_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const t[SPLITS] = { "1kHz", "1.5kHz", "2kHz", "3kHz", "4kHz", "6kHz" };
    (void)f; (void)n;
    cat(p, t[pick(v, SPLITS)]);
}
/* A list as a dial: 112 is a plain one. */
static void dial(int32_t v, int32_t count, void *bmp, int32_t x, int32_t y)
{
    uint32_t *k = KNOB(112);
    ((draw_fn)k[K_DRAW + 3])(&k[K_DRAW], 0, pick(v, count) * FULL / (count - 1), bmp, x, y);
}
static void mono_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    (void)f; (void)n;
    dial(v, MONOS, bmp, x, y);
}
static void split_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    (void)f; (void)n;
    dial(v, SPLITS, bmp, x, y);
}

/* ---- the parameters --------------------------------------------------------- */
/* Borrowed as for SONIC MAX. 125 itself, which other knobs borrow from, is
 * replaced last. */
static const struct param list[] = {
    { ID_MID, 71, 125, 1, 0, FULL, MID, width_text, 0, { "Mid Width", "MidWidth", "Mid" }, { "MID WIDTH", "MID" } },
    { ID_HIGH, 71, 125, 1, 0, FULL, MID, width_text, 0, { "High Width", "HiWidth", "High" }, { "HIGH WIDTH", "HIGH" } },
    { ID_SPLIT, 112, 113, 0, 2, LAST(SPLITS), 0x300, split_text, split_icon, { "Mid/High Split", "Split", "Split" }, { "MID/HIGH SPLIT", "SPLIT" } },
    { ID_MONO, 112, 113, 0, 2, LAST(MONOS), 0x300, mono_text, mono_icon, { "Mono Below", "MonoBel", "Mono" }, { "MONO BELOW", "MONO" } },
};
#define LIST (int32_t)(sizeof list / sizeof *list)

/* A preset from before the width control: its defaults, off, and nothing
 * modulating it. Bass focus's settings would mean something else here. */
void width_defaults(void *kit) { ui_reset(kit, list, LIST, WIDTH_FX); }

/* After the other effects' init functions: they borrow from bass focus. */
void width_init(void)
{
    ui_params(list, LIST, "Width", "WIDE");
    /* With no stored state to load, the OS has already filled in the preset
     * from bass focus's defaults, which are no steps of ours. */
    if (KIT_WORD(os_kit_data, WORD(ID_MONO)) > LAST(MONOS)
        || KIT_WORD(os_kit_data, WORD(ID_SPLIT)) > LAST(SPLITS)) {
        width_defaults(os_kit_data);
        ui_send(list, LIST);
        os_to_audio(WORD_ON, KIT_ON(os_kit_data));
    }
}

/* ---- the page --------------------------------------------------------------- */
/* Between the title and the knobs, y 31 to 55. Left how wide the sound is made
 * from 20 Hz to 20 kHz: a line in the middle is mono, the dots are 100 %, the
 * full height is 200 %. Right how alike left and right are: +1 mono, 0
 * unrelated, below 0 a mono sum loses sound. */
enum { MIDDLE = 43, WIDE = 84, TEXT_X = 107, BAR = 15 };
static const uint8_t mono_x[MONOS] = { 0, 13, 18, 22, 25, 28, 31 }, split_x[SPLITS] = { 48, 52, 56, 61, 64, 69 };

void width_draw(page *p, void *bmp)
{
    char text[16], *s = text;

    if (os_draw_busy(p, bmp)) return;
    PAGE_LINKS(p) = 0;
    os_draw_knobs(p, bmp);

    void *kit = os_kit();
    int32_t mono = pick(os_get(kit, ID_MONO), MONOS), split = split_x[pick(os_get(kit, ID_SPLIT), SPLITS)];
    int32_t mid = percent(os_get(kit, ID_MID)), high = percent(os_get(kit, ID_HIGH));
    for (int32_t x = 0; x < WIDE; x++) {
        int32_t up = clamp(x - split + 8, 0, 16);           /* sixteenths, over an octave to either side */
        int32_t keep = mono ? clamp((x - mono_x[mono] + 10) * 16 / 14, 0, 16) : 16;
        int32_t tall = (mid * (16 - up) + high * up) * keep * 12 / (200 * 256);
        if (!(x % 4)) {
            os_fill(bmp, x, MIDDLE - 6, x, MIDDLE - 6, 1);
            os_fill(bmp, x, MIDDLE + 6, x, MIDDLE + 6, 1);
        }
        os_fill(bmp, x, MIDDLE - tall, x, MIDDLE + tall, 1);
    }

    int32_t both = width_both, all = width_all, like = 0;
    if (all > 256) {                                        /* above about -60 dB */
        while (all > 1 << 20) { both >>= 1; all >>= 1; }
        like = clamp(both * 100 / all, -100, 100);
        *s++ = like < 0 ? '-' : '+';
        int32_t v = like < 0 ? -like : like;
        s = cat(num(s, v / 100), ".");
        num(num(s, v / 10 % 10), v % 10);
    } else
        cat(s, "--");
    os_text(bmp, OS_SMALL, TEXT_X, 50, 2, "CORR");
    os_text(bmp, OS_SMALL, TEXT_X, 42, 2, text);
    os_fill(bmp, TEXT_X - BAR, 34, TEXT_X + BAR, 34, 1);
    os_fill(bmp, TEXT_X, 32, TEXT_X, 36, 1);
    if (all > 256) {
        int32_t x = TEXT_X + like * BAR / 100;
        os_fill(bmp, x - 1, 32, x + 1, 36, 1);
    }
    os_draw_off(p, bmp);
}

static int32_t steps(uint32_t id) { return id == ID_MONO ? MONOS : id == ID_SPLIT ? SPLITS : 0; }

int32_t width_turn(page *p, event *e) { return ui_turn(p, e, steps); }
int32_t width_turn_base(char *p, event *e) { return ui_turn((page *)(p - 4), e, steps); }
int32_t width_key(page *p, event *e) { return ui_next(p, e, steps); }
