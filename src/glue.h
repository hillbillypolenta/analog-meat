/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GLUE's settings: shared by the audio part (glue.c) and the pages (glue_ui.c). */
#ifndef GLUE_H
#define GLUE_H
#include <stdint.h>

/* GLUE replaces the stock compressor: its effect, its pages and its parameters,
 * in its order. ID_NONE was its side-chain source. */
#define GLUE_ID 109
enum { ID_THR = GLUE_ID, ID_ATK, ID_REL, ID_MKP, ID_RAT, ID_NONE, ID_SCF, ID_MIX };
#define GLUE_FX 5                               /* the effect id */
/* The trial builds had it beside the compressor, in slot 4. */
#define TRIAL_ID 93
#define TRIAL_FX 0
#define TRIAL_THR 0x1fc0                        /* 10 dB: their threshold began at -30 dB */
#define GLUE_FULL 0x7f00                        /* a knob's top value */

enum { RATIOS = 3, ATTACKS = 6, RELEASES = 4, AUTO = RELEASES, FILTERS = 4 };

/* The threshold knob covers THR_RANGE dB from THR_LOW, against REFERENCE (log2.h). */
#define THR_LOW (-40)
#define THR_RANGE 40

/* For the meter, in log2, Q16 (65536 is 6.02 dB; the level is against
 * REFERENCE): the most since the page last looked. The page sets them back to METER_NONE. */
#define METER_NONE (-(32 << 16))
extern volatile int32_t glue_gr, glue_in;
#endif
