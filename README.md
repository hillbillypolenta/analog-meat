# Analog Meat

An alternate firmware for the Elektron Analog Heat +FX that turns it into an end-of-chain mastering box for live use. It keeps the analog Heat circuit and replaces the other seven effects.

![The new screens](docs/images/screens.png)

## What's in it

| Effect | Replaces | What it does |
|---|---|---|
| TRANSIENTS | Bits | Transient shaper, no threshold |
| HEAT | | Elektron's own, unchanged |
| G-EQ | Warble | Four-band EQ after the SSL G series |
| GLUE | Compressor | Bus compressor after the SSL G series |
| WIDTH | Bass focus | Stereo width in three bands, with mono bass |
| DYNAMIC EQ | Chorus | One band that turns down, or up, when it gets loud |
| SONIC MAX | Delay | Enhancer after the BBE 822A |
| LIMITER | Reverb | True-peak limiter, 0.5 to 2 ms look-ahead |

Also:

- **SPECTRUM and LOUDNESS screens.** Hold YES or NO on any page. They show third-octave bands, LUFS, true peak, loudness range and stereo correlation, measured at the outputs.
- **Little delay.** Only the limiter (its look-ahead) and SONIC MAX's PHASE hold the sound back, 4.3 ms at most for the two together.
- **A load meter** that a PC can read over USB.
- **A Christmas ham** in the boot animation.

The controls are explained in the [manual](docs/manual.md).

## Before you start

- **This is unofficial, and you use it at your own risk.** It has run on one real Analog Heat +FX. It can't be promised to work on yours, and installing modified firmware may affect your warranty.
- **Practise the recovery first.** If a build doesn't start, the way back is the startup menu, and that needs a DIN MIDI interface. See [installing](docs/installing.md).
- **Back up your presets.** Delay, reverb, chorus, bits, warble, the stock compressor and bass focus are gone, and so are their settings in your presets.
- The bootstrap, the updater and the FPGA image are never changed.

## Build it

There is no Elektron firmware in this repo, and no ready-made file to install. You build one from your own copy of the stock OS.

You need:

- Python 3
- The stock file `Analog-Heat+FX_OS1.02.syx`, from Elektron. Only this version works. Its SHA-256 is `85abe773c9e2284cd1b2aaaf1f599ec0f800f56f4b34127214fe998f1a2cfe63`
- [elektron-firmware-tool](https://github.com/mischa85/elektron-firmware-tool), built with `make`

Then:

    python3 build.py --tool path/to/elektron-firmware-tool --stock Analog-Heat+FX_OS1.02.syx --out analog-meat.syx

The script refuses any other stock file, checks every byte it replaces, and unpacks its own result to confirm that only the main OS changed. Please don't share the file it writes: it contains Elektron's code.

Next: [install it](docs/installing.md), then read the [manual](docs/manual.md).

## In this repo

| Path | What |
|---|---|
| `build.py` | makes the firmware from your stock file |
| `src/` | our source, C and ColdFire assembly |
| `prebuilt/` | `src/` compiled, so you don't need a compiler |
| `tests/` | PC tests of the sound: `python3 tests/run.py` |
| `tools/` | `healthlog.py` reads the load meter; `check.py` tests a build in an emulator |
| `docs/` | [manual](docs/manual.md), [installing](docs/installing.md), [developing](docs/developing.md), [notes on OS 1.02](docs/os102.md) |

## Licence and credits

GPL-2.0-or-later, see [LICENSE](LICENSE). G-EQ, GLUE and SONIC MAX are ports from [FLEXMODS](https://github.com/ceredmeat/FLEXMODS), and the load meter is a port of [DigiHealth](https://github.com/elekloader/digihealth). [CREDITS.md](CREDITS.md) lists where every part comes from.

This project is not affiliated with or endorsed by Elektron, or by the makers of any product named here. All names belong to their owners.
