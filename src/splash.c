/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The boot animation: a Christmas ham in place of the logo that rises from the
 * fire. The OS draws the fire, the simple logo and the movement as before. */
#include <stdint.h>
#include "splash_art.h"

struct bitmap {                                 /* the OS's */
    int32_t zero, wide, high, words;            /* words in a column */
    const uint32_t *picture, *mask;
};
static struct bitmap ham;

/* In place of the OS's "picture n of the logo": 0 to 5 by turns while it
 * rises, then 6 to 18, one after the other. */
const struct bitmap *splash_picture(const void *logo, int32_t n)
{
    int32_t i = n < 6 ? n % RISING : n - 6 < SETTLING ? n - 6 + RISING : RISING + SETTLING - 1;
    int32_t m = sizeof masks / sizeof *masks > 1 && n >= 6;

    (void)logo;
    ham = (struct bitmap){ 0, WIDE, HIGH, WORDS, pictures[i], masks[m] };
    return &ham;
}
