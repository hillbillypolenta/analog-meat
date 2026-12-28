/* SPDX-License-Identifier: GPL-2.0-or-later */
/* G-EQ for the Analog Heat +FX: its two pages, its parameters, and its part of
 * the guard for old presets. The picture is after FLEXMODS' mods/geq/geq.c.
 *
 * Page 1: a knob per band. Click it to change between gain and frequency; YES
 * changes all four. NO + a click of the main encoder: all gains to zero.
 * Page 2: low band's type, the mids' widths, high band's type. Turn or click a
 * type's knob to change it. */
#include <stdint.h>
#include "ui.h"
#include "geq.h"
#include "geq_tables.h"

/* ---- what the knobs say ----------------------------------------------------- */
static int32_t tenths_db(int32_t v) { return clamp((v - MID) * 150 / 0x3f00, -150, 150); }

/* 100 Q, 50 to 300, as the audio part has it */
static int32_t width(int32_t v)
{
    static const int16_t q[9] = { 50, 63, 78, 98, 122, 153, 192, 240, 300 };
    v = clamp(v, 0, FULL) * 128 / 127;
    int32_t i = v >> 12;
    return i > 7 ? 300 : q[i] + (((q[i + 1] - q[i]) * (v & 4095)) >> 12);
}

static void gain_text(void *f, char *p, int32_t size, int32_t v)
{
    int32_t d = tenths_db(v);
    (void)f; (void)size;
    cat(tenths(cat(p, d > 0 ? "+" : ""), d), "dB");
}
static void hz(char *p, int32_t band, int32_t v)
{
    int32_t f = eq_hz[freq_pos(band, v) >> 8];
    if (f < 1000) { cat(num(p, f), "Hz"); return; }
    p = num(p, f / 1000);
    if (f < 10000) { p = cat(p, "."); p = num(p, f / 10 % 100 / 10); p = num(p, f / 10 % 10); }
    else { p = cat(p, "."); p = num(p, f / 100 % 10); }
    cat(p, "kHz");
}
static void lf_text(void *f, char *p, int32_t n, int32_t v)  { (void)f; (void)n; hz(p, LF, v); }
static void lmf_text(void *f, char *p, int32_t n, int32_t v) { (void)f; (void)n; hz(p, LMF, v); }
static void hmf_text(void *f, char *p, int32_t n, int32_t v) { (void)f; (void)n; hz(p, HMF, v); }
static void hf_text(void *f, char *p, int32_t n, int32_t v)  { (void)f; (void)n; hz(p, HF, v); }
static void width_text(void *f, char *p, int32_t n, int32_t v)
{
    int32_t q = width(v);
    (void)f; (void)n;
    p = cat(num(cat(p, "Q "), q / 100), ".");
    num(num(p, q / 10 % 10), q % 10);
}
static void type_text(void *f, char *p, int32_t n, int32_t v)
{
    static const char *const name[3] = { "Shelf", "Bell", "HPF" };
    (void)f; (void)n;
    cat(p, name[clamp(v >> 8, SHELF, HIGHPASS)]);
}
/* A band's type as a little curve, drawn like a knob. */
static void type_icon(void *bmp, int32_t x, int32_t y, int32_t type, int32_t mirror)
{
    static const int8_t curve[3][17] = {
        { 5, 5, 5, 5, 5, 5, 4, 2, 0, -2, -4, -5, -5, -5, -5, -5, -5 },
        { -5, -5, -5, -5, -4, -2, 1, 4, 5, 4, 1, -2, -4, -5, -5, -5, -5 },
        { -6, -3, 0, 2, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5 },
    };
    const int8_t *c = curve[clamp(type, SHELF, HIGHPASS)];
    for (int32_t i = 0; i < 17; i++) {
        int32_t h = c[i], next = i < 16 ? c[i + 1] : h;
        int32_t lo = h > next + 1 ? next + 1 : h, hi = h < next - 1 ? next - 1 : h;
        int32_t at = mirror ? x + 8 - i : x - 8 + i;
        os_fill(bmp, at, y + lo, at, y + hi, 1);
    }
}
static void low_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    (void)f; (void)n;
    type_icon(bmp, x, y, v >> 8, 0);
}
static void high_icon(void *f, int32_t n, int32_t v, void *bmp, int32_t x, int32_t y)
{
    (void)f; (void)n;
    type_icon(bmp, x, y, v >> 8, 1);
}

/* ---- the parameters --------------------------------------------------------- */
/* 71: EQ low (a centred knob, but it moves in very fine steps); 125: bass focus
 * frequency (plain); 108: reverb's mode (a list) */
static const struct param list[] = {
    { 117, 71, 125, 1, 0, FULL, MID, gain_text, 0, { "Low Gain", "Low Gain", "LF" }, { "LOW GAIN", "LF" } },
    { 118, 71, 125, 1, 0, FULL, MID, gain_text, 0, { "Low Mid Gain", "LMF Gain", "LMF" }, { "LOW MID GAIN", "LMF" } },
    { 119, 71, 125, 1, 0, FULL, MID, gain_text, 0, { "High Mid Gain", "HMF Gain", "HMF" }, { "HIGH MID GAIN", "HMF" } },
    { 120, 71, 125, 1, 0, FULL, MID, gain_text, 0, { "High Gain", "HighGain", "HF" }, { "HIGH GAIN", "HF" } },
    { 121, 125, 125, 0, 3, FULL, 0x3700, lf_text, 0, { "Low Freq", "Low Freq", "LF Hz" }, { "LOW FREQ", "LF HZ" } },
    { 122, 125, 125, 0, 3, FULL, MID, lmf_text, 0, { "Low Mid Freq", "LMF Freq", "LMFHz" }, { "LOW MID FREQ", "LMF HZ" } },
    { 123, 125, 125, 0, 3, FULL, MID, hmf_text, 0, { "High Mid Freq", "HMF Freq", "HMFHz" }, { "HIGH MID FREQ", "HMF HZ" } },
    { 124, 125, 125, 0, 3, FULL, MID, hf_text, 0, { "High Freq", "HighFreq", "HF Hz" }, { "HIGH FREQ", "HF HZ" } },
    { 106, 125, 125, 0, 3, FULL, MID, width_text, 0, { "Low Mid Width", "LMF Q", "LMF Q" }, { "LOW MID WIDTH", "LMF Q" } },
    { 107, 125, 125, 0, 3, FULL, MID, width_text, 0, { "High Mid Width", "HMF Q", "HMF Q" }, { "HIGH MID WIDTH", "HMF Q" } },
    { 105, 108, 108, 0, 2, 0x200, 0, type_text, low_icon, { "Low Type", "Low Type", "Low" }, { "LOW TYPE", "LOW" } },
    { 108, 108, 108, 0, 2, 0x100, 0, type_text, high_icon, { "High Type", "HighType", "High" }, { "HIGH TYPE", "HIGH" } },
};
#define LIST (int32_t)(sizeof list / sizeof *list)

/* A preset from before G-EQ: flat, off, and nothing modulating it. */
void geq_defaults(void *kit) { ui_reset(kit, list, LIST, 6); }

void geq_init(void)
{
    ui_params(list, LIST, "G-EQ", "GEQ");
    /* With no stored state to load, the OS has already filled in the preset
     * from the old defaults. No reverb setting left there passes for a type. */
    if (KIT_WORD(os_kit_data, WORD(ID_LTYPE)) > 0x200) {
        geq_defaults(os_kit_data);
        ui_send(list, LIST);
    }
}

/* ---- the pages -------------------------------------------------------------- */
/* Between the title and the knobs: 20 Hz to 20 kHz across, 15 dB up and down. */
enum { TOP = 55, ZERO = 43, BOTTOM = 31 };
struct settings { int32_t db[BANDS], pos[BANDS], q[BANDS], type[BANDS]; };

static int32_t height(int32_t db) { return clamp(ZERO + db * 12 / 150, BOTTOM, TOP); }

/* A band's part of the curve at table position `at`, in tenths of a dB: close
 * to the filter's own, and cheap enough to draw while a knob turns. */
static int32_t band_db(const struct settings *s, int32_t b, int32_t at)
{
    int32_t d = at - s->pos[b], db = s->db[b];
    if (s->type[b] == HIGHPASS)                         /* 12 dB an octave */
        return d < 0 ? -30 + d * 120 / 26 : d < 13 ? -30 * (13 - d) / 13 : 0;
    if (!db) return 0;
    if (s->type[b] == BELL) {
        int32_t z = d * s->q[b] * 3 / 52;
        return db * 100 / (100 + z * z / 100);
    }
    int32_t t = clamp((b == LF ? -d : d) + 26, 0, 52);
    return db * (t * t * (156 - 2 * t) / (52 * 52)) / 52;
}

void geq_draw(page *p, void *bmp)
{
    struct settings s;
    void *kit;
    int32_t last = 0;

    if (os_draw_busy(p, bmp)) return;
    PAGE_LINKS(p) = 0;
    os_draw_knobs(p, bmp);
    kit = os_kit();
    for (int32_t b = 0; b < BANDS; b++) {
        s.db[b] = tenths_db(os_get(kit, ID_GAIN + b));
        s.pos[b] = freq_pos(b, os_get(kit, ID_FREQ + b)) >> 8;
        s.q[b] = 71;
        s.type[b] = BELL;
    }
    s.type[LF] = os_get(kit, ID_LTYPE) >> 8;
    s.type[HF] = os_get(kit, ID_HTYPE) >> 8;
    s.q[LMF] = width(os_get(kit, ID_LMQ));
    s.q[HMF] = width(os_get(kit, ID_HMQ));

    for (int32_t x = 0; x < 128; x += 4) os_fill(bmp, x, ZERO, x, ZERO, 1);
    for (int32_t x = 0; x < 128; x++) {
        int32_t db = 0, y, from, to;
        for (int32_t b = 0; b < BANDS; b++) db += band_db(&s, b, x * 2);
        y = height(db);
        from = to = y;
        if (x && last < y) from = last + 1;
        if (x && last > y) to = last - 1;
        os_fill(bmp, x, from, x, to, 1);
        last = y;
    }
    for (int32_t b = 0; b < BANDS; b++) {               /* the handles */
        int32_t x = s.pos[b] / 2, y = s.type[b] == HIGHPASS ? ZERO - 2 : height(s.db[b]);
        os_fill(bmp, x - 2, y - 2, x + 2, y + 2, 0);
        os_fill(bmp, x - 1, y - 1, x + 1, y + 1, 1);
    }
    os_draw_off(p, bmp);
}

static page *yes;                           /* where YES went down, until anything else happens */

static int32_t clicks(uint32_t id) { return id != ID_LMQ && id != ID_HMQ; }

int32_t geq_turn(page *p, event *e)
{
    yes = 0;
    return ui_turn(p, e, clicks);
}
/* Turns arrive through the page's second base class, 4 bytes in. */
int32_t geq_turn_base(char *p, event *e) { return geq_turn((page *)(p - 4), e); }

int32_t geq_key(page *p, event *e)
{
    uint32_t *ids = PAGE_IDS(p);
    int32_t flags = EVENT_FLAGS(e), v, click, done;

    if (EVENT_KEY(e) == KEY_MAIN && (flags & PRESS) && os_key_held(KEY_NO)) {
        if (!(flags & REPEAT))
            for (int32_t b = 0; b < BANDS; b++) os_set(os_kit(), ID_GAIN + b, MID, 1, 1);
        yes = 0;
        os_page_redraw(p);
        return 1;
    }
    click = ui_click(p, e, clicks, &v);
    done = os_page_key(p, e);
    if (EVENT_KEY(e) == KEY_YES && !(flags & (PRESS | REPEAT)) && yes == p && ids[0] != ID_LTYPE) {
        /* All to frequency, or back to gain if any shows its frequency. */
        uint32_t first = ID_FREQ;
        for (int32_t b = 0; b < BANDS; b++) if (ids[b] >= ID_FREQ) first = ID_GAIN;
        for (int32_t b = 0; b < BANDS; b++) {
            ids[b] = first + b;
            os_knob_reset((char *)p + 148, b);
        }
        os_page_redraw(p);
        done = 1;
    }
    yes = EVENT_KEY(e) == KEY_YES && (flags & PRESS) && !(flags & REPEAT)
          && !os_key_held(KEY_NO) ? p : 0;      /* with NO it switches the effect on or off */
    if (click) {
        int32_t knob = EVENT_KEY(e) - KEY_KNOB1;
        uint32_t id = ids[knob];
        if (id == ID_LTYPE) v = v >= HIGHPASS << 8 ? 0 : v + 0x100;
        else if (id == ID_HTYPE) v = v >= BELL << 8 ? 0 : v + 0x100;
        else ids[knob] = id < ID_FREQ ? id + BANDS : id - BANDS;
        if (v != os_get(os_kit(), id)) os_set(os_kit(), id, v, 1, 1);
        ui_clicked(p, knob);
    }
    return done;
}
