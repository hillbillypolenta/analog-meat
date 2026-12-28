/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdint.h>
#include "ui.h"

/* ---- words ---------------------------------------------------------------- */
char *cat(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}
char *num(char *p, int32_t n)
{
    if (n >= 10) p = num(p, n / 10);
    *p++ = '0' + n % 10;
    *p = 0;
    return p;
}
char *tenths(char *p, int32_t n)
{
    if (n < 0) { *p++ = '-'; n = -n; }
    return num(cat(num(p, n / 10), "."), n % 10);
}

/* ---- parameters ------------------------------------------------------------- */
/* What std::function calls to copy or destroy one; ours hold nothing. */
static int32_t no_storage(void) { return 0; }

void ui_params(const struct param *list, int32_t n, const char *effect, const char *shorter)
{
    char scratch[4];
    for (const struct param *s = list; s < list + n; s++) {
        uint32_t *d = PARAM(s->id), *k = KNOB(s->id);
        const char *const names[8] = { s->name[0], s->name[1], s->name[2], effect, shorter,
                                       s->caps[0], s->caps[1], effect };
        d[P_KIND] = s->kind;
        d[P_MIN] = 0; d[P_MAX] = s->max; d[P_DEFAULT] = s->def;
        d[P_STEP] = 0x100; d[P_BIGSTEP] = s->kind == 2 ? 0x100 : 0x800;
        d[P_FLAGS] = s->bipolar ? 0x01000100 : 0x100;
        for (int32_t i = 0; i < 8; i++) os_string(&d[P_NAMES + i], names[i], scratch);
        d[P_TEXT] = d[P_TEXT + 1] = 0;
        d[P_TEXT + 2] = (uint32_t)no_storage;
        d[P_TEXT + 3] = (uint32_t)s->text;
        for (int32_t i = 0; i < 4; i++) d[P_VALID + i] = PARAM(125)[P_VALID + i];   /* 0 to 0x7f00 */
        for (int32_t i = 0; i < 17; i++) k[i] = KNOB(i > 0 && i < 5 ? s->feel : s->like)[i];
        if (s->draw) {
            k[K_DRAW] = k[K_DRAW + 1] = 0;
            k[K_DRAW + 2] = (uint32_t)no_storage;
            k[K_DRAW + 3] = (uint32_t)s->draw;
        }
        if (s->kind == 2) { d[P_MODULATE] = 0; *(uint8_t *)&d[P_MODULATE + 1] = 0; }
    }
}

void ui_retarget(void *kit, int32_t from, int32_t n, int32_t to)
{
    /* The preset's modulation targets: envelope, LFO 1-3, CV and pedal inputs.
     * The high byte is the target's word. */
    static const uint8_t targets[] = { 24, 66, 31, 32, 41, 42, 51, 52, 58, 60, 62, 64 };
    for (uint32_t t = 0; t < sizeof targets; t++) {
        int32_t v = KIT_WORD(kit, targets[t]), i = (v >> 8) - from;
        if (i >= 0 && i < n) KIT_WORD(kit, targets[t]) = to < 0 ? 0 : v + ((to - from) << 8);
    }
}

void ui_reset(void *kit, const struct param *list, int32_t n, int32_t fx)
{
    for (int32_t i = 0; i < n; i++) {
        KIT_WORD(kit, WORD(list[i].id)) = list[i].def;
        ui_retarget(kit, WORD(list[i].id), 1, -1);
    }
    for (int32_t i = 0; i < 8; i++)
        if (KIT_ORDER(kit)[i] == fx) KIT_ON(kit) &= ~(1 << i);
}

void ui_send(const struct param *list, int32_t n)
{
    for (int32_t i = 0; i < n; i++) os_to_audio(WORD(list[i].id), list[i].def);
}

/* ---- clicks ----------------------------------------------------------------- */
/* Pushing a knob tends to turn it a little too. Such a nudge must neither spoil
 * the click nor change anything: one just before the push is taken back, one
 * during it waits until it is clearly a turn, one just after it is ignored. */
enum { NUDGE = 12, NUDGE_LATER = 5 };       /* encoder steps (five or so to a value's step):
                                             * soon after the push, and then */
static struct { int32_t knob; uint32_t id, at; int32_t back, steps; } push = { -1, 0, 0, 0, 0 };
static struct { int32_t knob; uint32_t id, from, last; int32_t value, steps; } turned = { -1, 0, 0, 0, 0, 0 };
static struct { int32_t knob; uint32_t at; } clicked = { -1, 0 };

static int32_t size(int32_t v) { return v < 0 ? -v : v; }

int32_t ui_turn(page *p, event *e, int32_t (*clicks)(uint32_t))
{
    int32_t knob = TURN_KNOB(e), steps = TURN_STEPS(e);
    uint32_t now = TIMER, id;

    if (knob < 0 || knob >= KNOBS || !clicks(id = PAGE_IDS(p)[knob])) return os_page_turn(p, e);
    if (clicked.knob >= 0 && now - clicked.at > MS(120)) clicked.knob = -1;
    if (clicked.knob == knob) return 1;
    if (push.knob == knob) {
        push.steps += steps;
        if (size(push.steps) < (now - push.at < MS(250) ? NUDGE : NUDGE_LATER)) return 1;
        TURN_STEPS(e) = push.steps;             /* a turn after all: catch up */
        push.knob = -1;
    }
    if (turned.knob != knob || turned.id != id || now - turned.last > MS(150)) {
        turned.knob = knob;
        turned.id = id;
        turned.from = now;
        turned.value = os_get(os_kit(), id);
        turned.steps = 0;
    }
    turned.last = now;
    turned.steps += size(steps);
    return os_page_turn(p, e);
}

int32_t ui_click(page *p, event *e, int32_t (*clicks)(uint32_t), int32_t *value)
{
    uint32_t *ids = PAGE_IDS(p), now = TIMER;
    int32_t knob = EVENT_KEY(e) - KEY_KNOB1, flags = EVENT_FLAGS(e);

    if (knob >= 0 && knob < KNOBS && clicks(ids[knob])) {
        uint32_t id = ids[knob];
        if ((flags & PRESS) && !(flags & REPEAT)) {
            push.knob = os_key_held(KEY_NO) ? -1 : knob;    /* NO + click: back to default */
            push.id = id;
            push.at = now;
            push.steps = 0;
            push.back = turned.knob == knob && turned.id == id && turned.steps <= NUDGE
                        && now - turned.last < MS(150) && now - turned.from < MS(300)
                      ? turned.value : os_get(os_kit(), id);
            turned.knob = -1;
        } else if (flags & REPEAT) {
            push.knob = -1;                                 /* held down, not clicked */
        } else {                                            /* released */
            if (push.knob == knob && push.id == id) {   /* and not turned either */
                push.knob = -1;
                *value = push.back;
                return 1;
            }
            push.knob = -1;
        }
    }
    return 0;
}

void ui_clicked(page *p, int32_t knob)
{
    clicked.knob = knob;
    clicked.at = TIMER;
    os_knob_reset((char *)p + 148, knob);
    os_page_show(p, PAGE_IDS(p)[knob]);
    os_page_redraw(p);
}

int32_t ui_next(page *p, event *e, int32_t (*steps)(uint32_t))
{
    int32_t v, click = ui_click(p, e, steps, &v), done = os_page_key(p, e);
    if (click) {
        int32_t knob = EVENT_KEY(e) - KEY_KNOB1;
        uint32_t id = PAGE_IDS(p)[knob];
        os_set(os_kit(), id, v >= (steps(id) - 1) << 8 ? 0 : v + 0x100, 1, 1);
        ui_clicked(p, knob);
    }
    return done;
}
