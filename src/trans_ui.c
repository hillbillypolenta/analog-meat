/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The transient shaper for the Analog Heat +FX: its page, its parameters, and
 * its part of the guard for old presets. */
#include <stdint.h>
#include "ui.h"
#include "limit.h"
#include "trans.h"

#define FULL TRANS_FULL
#define MID TRANS_MID

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- what the knobs say ----------------------------------------------------- */
/* -most to most, with a sign */
static int32_t around(int32_t v, int32_t most)
{
    v = clamp(v, 0, FULL) - MID;
    return v * most / (v > 0 ? FULL - MID : MID);
}
static void shape_text(void *f, char *p, int32_t n, int32_t v)
{
    int32_t d = around(v, 100);
    (void)f; (void)n;
    cat(num(cat(p, d > 0 ? "+" : d < 0 ? "-" : ""), d < 0 ? -d : d), "%");
}
static void level_text(void *f, char *p, int32_t n, int32_t v)
{
    int32_t d = around(v, 120);
    (void)f; (void)n;
    cat(tenths(cat(p, d > 0 ? "+" : ""), d), "dB");
}
static void blend_text(void *f, char *p, int32_t n, int32_t v)
{
    (void)f; (void)n;
    cat(num(p, clamp(v, 0, FULL) * 100 / FULL), "%");
}

/* ---- the parameters --------------------------------------------------------- */
/* Borrowed as for SONIC MAX. */
static const struct param list[] = {
    { ID_ATTACK, 71, 125, 1, 0, FULL, MID, shape_text, 0, { "Attack", "Attack", "Atk" }, { "ATTACK", "ATK" } },
    { ID_SUSTAIN, 71, 125, 1, 0, FULL, MID, shape_text, 0, { "Sustain", "Sustain", "Sus" }, { "SUSTAIN", "SUS" } },
    { ID_LEVEL, 71, 125, 1, 0, FULL, MID, level_text, 0, { "Output Level", "Out Lev", "Out" }, { "OUTPUT LEVEL", "OUT" } },
    { ID_BLEND, 112, 112, 0, 3, FULL, FULL, blend_text, 0, { "Dry/Wet Mix", "Mix", "Mix" }, { "DRY/WET MIX", "MIX" } },
};
#define LIST (int32_t)(sizeof list / sizeof *list)

/* A preset from before the shaper: its defaults, off, and nothing modulating it. */
void trans_defaults(void *kit) { ui_reset(kit, list, LIST, TRANS_FX); }

/* Before the limiter's init function, see below. */
void trans_init(void)
{
    ui_params(list, LIST, "Transients", "TRAN");
    /* With no stored state to load, the OS has already filled in the preset
     * from the removed effects' defaults. Sample rate reduction's could pass
     * for ours, but reverb's are no steps of the limiter's. */
    if (KIT_WORD(os_kit_data, WORD(ID_REL)) > (RELEASES - 1) << 8
        || KIT_WORD(os_kit_data, WORD(ID_LOOK)) > (LOOKS - 1) << 8) {
        trans_defaults(os_kit_data);
        ui_send(list, LIST);
    }
}

/* ---- the page --------------------------------------------------------------- */
/* Between the title and the knobs, y 31 to 55. Left the last four seconds of
 * what the shaper did, a pixel a dB: up from the middle line is louder, down is
 * quieter, the newest at the right. Right the most of both in two seconds. */
enum { MIDDLE = 43, HIGH = 12, WIDE = 84, TEXT_X = 107, HOLD = 40 };
static uint8_t above[WIDE], below[WIDE], newest;            /* pixels */
static int32_t most, least, most_since, least_since;        /* tenths of a dB, draws */

static int32_t tenths_of(int32_t log2) { return log2 / 1089; }
static void number(void *bmp, int32_t y, const char *name, int32_t db)
{
    char text[16];
    tenths(cat(text, db > 0 ? "+" : ""), db);
    os_text(bmp, OS_SMALL, TEXT_X, y + 6, 2, name);
    os_text(bmp, OS_SMALL, TEXT_X, y, 2, text);
}

void trans_draw(page *p, void *bmp)
{
    int32_t up = tenths_of(trans_up), down = tenths_of(trans_down);

    trans_up = trans_down = 0;
    above[newest] = clamp((up + 5) / 10, 0, HIGH);
    below[newest] = clamp((5 - down) / 10, 0, HIGH);
    newest = newest == WIDE - 1 ? 0 : newest + 1;
    if (up >= most || ++most_since > HOLD) { most = up; most_since = 0; }
    if (down <= least || ++least_since > HOLD) { least = down; least_since = 0; }
    if (os_draw_busy(p, bmp)) return;
    PAGE_LINKS(p) = 0;
    os_draw_knobs(p, bmp);

    for (int32_t y = MIDDLE - 12; y <= MIDDLE + 12; y += 6)
        for (int32_t x = 0; x < WIDE; x += 6) os_fill(bmp, x, y, x, y, 1);
    for (int32_t x = 0, i = newest; x < WIDE; x++) {
        os_fill(bmp, x, MIDDLE - below[i], x, MIDDLE + above[i], 1);
        i = i == WIDE - 1 ? 0 : i + 1;
    }
    number(bmp, 44, "UP", most);
    number(bmp, 31, "DOWN", least);
    os_draw_off(p, bmp);
}

static int32_t steps(uint32_t id) { (void)id; return 0; }

int32_t trans_turn(page *p, event *e) { return ui_turn(p, e, steps); }
int32_t trans_turn_base(char *p, event *e) { return ui_turn((page *)(p - 4), e, steps); }
int32_t trans_key(page *p, event *e) { return ui_next(p, e, steps); }
