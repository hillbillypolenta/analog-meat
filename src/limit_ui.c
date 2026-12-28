/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The limiter for the Analog Heat +FX: its page, its parameters, and its part
 * of the guard for old presets.
 *
 * Gain, ceiling, release, look-ahead; the last two go in steps, and a
 * click takes the next one. */
#include <stdint.h>
#include "ui.h"
#include "limit.h"

#define FULL LIMIT_FULL
#define LAST(count) (((count) - 1) << 8)

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t pick(int32_t v, int32_t count) { return clamp(v >> 8, 0, count - 1); }

/* ---- what the knobs say ----------------------------------------------------- */
static void gain_text(void *f, char *p, int32_t n, int32_t v)
{
    int32_t d = clamp(v, 0, FULL) * (10 * GAIN_DB) / FULL;
    (void)f; (void)n;
    cat(tenths(cat(p, d > 0 ? "+" : ""), d), "dB");
}
static void ceiling_text(void *f, char *p, int32_t n, int32_t v)
{
    (void)f; (void)n;
    cat(tenths(p, (clamp(v, 0, FULL) - FULL) * (10 * CEIL_DB) / FULL), "dB");
}
static void release_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const t[RELEASES] = { "Auto", "20ms", "50ms", "100ms", "200ms", "400ms" };
    (void)f; (void)n;
    cat(p, t[pick(v, RELEASES)]);
}
static void look_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const t[LOOKS] = { "0.5ms", "1ms", "2ms" };
    (void)f; (void)n;
    cat(p, t[pick(v, LOOKS)]);
}
/* A list as a dial: 112 is a plain one. */
static void dial(int32_t v, int32_t count, void *bmp, int32_t x, int32_t y)
{
    uint32_t *k = KNOB(112);
    ((draw_fn)k[K_DRAW + 3])(&k[K_DRAW], 0, pick(v, count) * FULL / (count - 1), bmp, x, y);
}
static void release_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    (void)f; (void)n;
    dial(v, RELEASES, bmp, x, y);
}
static void look_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    (void)f; (void)n;
    dial(v, LOOKS, bmp, x, y);
}

/* ---- the parameters --------------------------------------------------------- */
/* Borrowed as for SONIC MAX. */
static const struct param list[] = {
    { ID_GAIN, 112, 112, 0, 3, FULL, 0, gain_text, 0, { "Input Gain", "In Gain", "Gain" }, { "INPUT GAIN", "GAIN" } },
    { ID_CEIL, 112, 112, 0, 3, FULL, FULL / 2, ceiling_text, 0, { "Ceiling", "Ceiling", "Ceil" }, { "CEILING", "CEIL" } },
    { ID_REL, 112, 113, 0, 2, LAST(RELEASES), 0, release_text, release_icon, { "Release Time", "Release", "Rel" }, { "RELEASE TIME", "REL" } },
    { ID_LOOK, 112, 113, 0, 2, LAST(LOOKS), LAST(LOOKS), look_text, look_icon, { "Look-ahead", "LookAhd", "Look" }, { "LOOK-AHEAD", "LOOK" } },
};
#define LIST (int32_t)(sizeof list / sizeof *list)

/* A preset from before the limiter: its defaults, off, and nothing modulating it. */
void limit_defaults(void *kit) { ui_reset(kit, list, LIST, LIMIT_FX); }

void limit_init(void)
{
    ui_params(list, LIST, "Limiter", "LIM");
    /* With no stored state to load, the OS has already filled in the preset
     * from reverb's defaults, which are no release and look-ahead of ours. */
    if (KIT_WORD(os_kit_data, WORD(ID_REL)) > LAST(RELEASES)
        || KIT_WORD(os_kit_data, WORD(ID_LOOK)) > LAST(LOOKS)) {
        limit_defaults(os_kit_data);
        ui_send(list, LIST);
    }
}

/* ---- the page --------------------------------------------------------------- */
/* Between the title and the knobs, y 31 to 55. Left the last four seconds of
 * gain reduction, hanging from the top, 2 pixels a dB, a dotted line every 3 dB;
 * the newest at the right. Right the reduction now, and the most in two seconds. */
enum { TOP = 55, HIGH = 24, WIDE = 84, TEXT_X = 107, HOLD = 40 };
static uint8_t history[WIDE], newest;           /* pixels */
static int32_t most, since;                     /* tenths of a dB, draws */

static void number(void *bmp, int32_t y, const char *name, int32_t db)
{
    char text[16];
    tenths(text, -db);
    os_text(bmp, OS_SMALL, TEXT_X, y + 6, 2, name);
    os_text(bmp, OS_SMALL, TEXT_X, y, 2, text);
}

void limit_draw(page *p, void *bmp)
{
    int32_t gr = limit_gr / 1089;               /* log2, Q16 -> tenths of a dB */

    limit_gr = 0;
    history[newest] = clamp((gr + 2) / 5, 0, HIGH);
    newest = newest == WIDE - 1 ? 0 : newest + 1;
    if (gr >= most || ++since > HOLD) {
        most = gr;
        since = 0;
    }
    if (os_draw_busy(p, bmp)) return;
    PAGE_LINKS(p) = 0;
    os_draw_knobs(p, bmp);

    os_fill(bmp, 0, TOP, WIDE - 1, TOP, 1);
    for (int32_t y = TOP - 6; y > TOP - HIGH; y -= 6)
        for (int32_t x = 0; x < WIDE; x += 6) os_fill(bmp, x, y, x, y, 1);
    for (int32_t x = 0, i = newest; x < WIDE; x++) {
        if (history[i]) os_fill(bmp, x, TOP - history[i], x, TOP, 1);
        i = i == WIDE - 1 ? 0 : i + 1;
    }
    number(bmp, 44, "GR", gr);
    number(bmp, 31, "MAX", most);
    os_draw_off(p, bmp);
}

static int32_t steps(uint32_t id) { return id == ID_REL ? RELEASES : id == ID_LOOK ? LOOKS : 0; }

int32_t limit_turn(page *p, event *e) { return ui_turn(p, e, steps); }
int32_t limit_turn_base(char *p, event *e) { return ui_turn((page *)(p - 4), e, steps); }
int32_t limit_key(page *p, event *e) { return ui_next(p, e, steps); }
