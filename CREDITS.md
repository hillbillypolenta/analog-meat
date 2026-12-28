# Credits

All of our source is GPL-2.0-or-later, except `docs/elektron.js` (MIT). Keep that licence and this list with it. File names are those in `src/` unless a path is given. `prebuilt/` is the same source, compiled.

| Part | Files | Comes from |
|---|---|---|
| G-EQ | `geq*.c`, `geq.h`, `geq_band.s`, `geq_tables.h` | Ported from FLEXMODS (`mods/geq`), GPL-2.0-or-later. After the SSL G-series EQ. Filters in Zavalishin's form, bell and shelf mixes after Andrew Simper |
| GLUE | `glue*.c`, `glue.h` | Ported from FLEXMODS (`mods/glue`), GPL-2.0-or-later. After the SSL G-series bus compressor |
| SONIC MAX | `smax*.c`, `smax.h` | Ported from FLEXMODS (`mods/maximizer`), GPL-2.0-or-later. After the BBE 822A; not made or endorsed by BBE Sound |
| Limiter | `limit*.c`, `limit.h`, `limit_peaks.s` | Written for this project by Claude; no limiter's code was copied. See below |
| Width | `width*.c`, `width.h` | Written for this project by Claude. The idea of a width control for each of three bands is after the Endorphin.es Golden Master; no code or measurements of it were used, and it is not made or endorsed by Endorphin.es. Its low cut has Zavalishin's form |
| Transient shaper | `trans*.c`, `trans.h` | Written for this project by Claude. The idea, comparing envelopes instead of using a threshold, is after SPL's Transient Designer; not made or endorsed by SPL. The shaper in rytm-mods-src (GPL-2.0-only) was looked at earlier for its CPU load and settings; none of its code was used |
| Dynamic EQ | `dyn*.c`, `dyn_band.s`, `dyn.h` | Written for this project by Claude. The filter is the same kind as G-EQ's (Zavalishin's form, bell after Andrew Simper), and its inner loop follows our `geq_band.s`. It uses G-EQ's frequency tables |
| Meters | `meter*.c`, `meter.h`, `meter*.s`, `meter_tables.*` | Written for this project by Claude, after the published methods: ITU-R BS.1770 (weighting, gating), EBU Tech 3341 and 3342 (time windows, loudness range). The choice of figures and the layout are inspired by TC Electronic's Clarity M; no code or graphics of it were used, and it is not made or endorsed by TC Electronic. The weighting filters run in `geq_band.s`, the true peaks in `limit_peaks.s` |
| Boot animation's ham | `splash.c`, `splash_art.*` | Drawn for this project by Claude, from curves; no existing picture was copied. The fire, the first logo and the movement are the OS's own. DigiSplash (https://github.com/DigiAlchemydsp/DigiSplash, GPL-2.0-or-later) was read for how splash screens can be changed; none of its code was used |
| Multiply helpers | `emac.h` | After FLEXMODS (`mods/common/fmul.h`), GPL-2.0-or-later. Used by all seven effects and the meters |
| Decibel helpers | `log2.h` | Written for this project, except the curve in `log2q`, after FLEXMODS' GLUE. Used by GLUE, SONIC MAX, the limiter, the transient shaper, the dynamic EQ and the meters |
| Load meter | `health.s`, `tools/healthlog.py` | Ported from DigiHealth, GPL-2.0-or-later |
| Slots, preset guard, page code, build and check scripts | `slots.s`, `ui.c`, `ui.h`, `os102.h`, `build.py`, `tools/check.py`, `tests/` | Written for this project by Claude |
| Web builder | `docs/index.html`, `docs/builder.js`, `docs/patch.json`, `tests/test_web.mjs` | Written for this project by Claude |
| Unpacking and packing in the browser | `docs/elektron.js` | Ported to JavaScript from elektron-firmware-tool (https://github.com/mischa85/elektron-firmware-tool), MIT licence, copyright (c) 2026 Marcel Bierling. The licence text is in the file, which stays under it |
| Emulator support for the +FX | `tools/digiemu-heat-fx.patch` | Written for this project by Claude, for digiemu (GPL-2.0-or-later), and under the same licence |

- FLEXMODS: https://github.com/ceredmeat/FLEXMODS
- DigiHealth: https://github.com/elekloader/digihealth

Tools used, not included: digiemu (https://github.com/elekloader/digiemu) and elektron-firmware-tool (https://github.com/mischa85/elektron-firmware-tool).

No Elektron firmware is included. Elektron, Analog Heat and the other names here belong to their owners, and none of them made or endorsed this.

## The limiter's ideas

These are common techniques, written from general knowledge without following one source:

- Look-ahead limiting: the lowest gain needed over a short window, then moving averages to smooth it.
- Measuring true peaks at four times the sample rate, as in the ITU-R BS.1770 recommendation. The filters are our own, not the ones printed there.
- An automatic release that is quick after short hits and slower after long reduction, as many bus compressors and limiters have. GLUE's Auto has the same aim; the limiter's works differently.

Working out the gain once for every 4 frames is the same approach as in GLUE.
