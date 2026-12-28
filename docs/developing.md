# Developing

## Build from source

After editing `src/`, add `--assemble` to the usual command. It needs `m68k-linux-gnu` gcc and binutils (`gcc-m68k-linux-gnu` on Debian and Ubuntu), and updates `prebuilt/`. Commit `prebuilt/` together with the source it came from.

| Option | Builds |
|---|---|
| (none) | everything |
| `--no-health` | without the load meter |
| `--empty` | the scaffold alone: five empty slots, stock compressor and bass focus |
| `--keep-fx` | the stock OS and its effects, plus the load meter |
| `--trap` | with illegal instructions in all freed code, to catch stray calls |
| `--test-effect SLOT` | empty, with a -6 dB trim in one slot, and traps |

## The web builder

`docs/` is also a web page (GitHub Pages: Settings > Pages, deploy from a branch, `main`, `/docs`). `builder.js` does what `build.py` does, with the data in `patch.json`, and refuses to hand out a file whose SHA-256 differs from the one `build.py` made. So after any change to the firmware, write that data again and commit it too:

    python3 build.py --tool ... --stock ... --out analog-meat.syx --web docs/patch.json

`patch.json` holds only our bytes and where they go. To try the page locally: `python3 -m http.server -d docs`, then open http://localhost:8000.

## Test

- `python3 tests/run.py` compiles the audio parts for the PC and tests them: response, noise, clicks, overload, levels, loudness cases. It needs gcc and numpy, and takes about 15 seconds. `-v` shows the figures.
- `node tests/test_web.mjs` tests the web builder and tells you if `docs/patch.json` is older than `prebuilt/`. Add the path of your stock file to make the whole firmware too. It needs Node 22.
- `tools/check.py` runs a whole build in [digiemu](https://github.com/elekloader/digiemu) and compares it with stock: container, bootloader, start-up, every button and knob, timing. Check out digiemu at `6f2d619`, apply `tools/digiemu-heat-fx.patch` with `git am`, install its patched Unicorn (`tools/install-patched-unicorn.sh` there), and from the digiemu folder run

      .venv/bin/python path/to/tools/check.py BUILD.syx --stock STOCK.syx --work SOME_DIR

  It takes about five minutes the first time. A pass covers only what digiemu models: not the FPGA, the analog board, USB, memory delays or the real panel.

**Never change the bootstrap or raise its version**, and leave the FPGA image alone. A higher bootstrap version makes the device rewrite its bootstrap, which can't be undone.

## Source

| Files in `src/` | What |
|---|---|
| `slots.s` | calls the effects, names, boot hook, guard for old presets |
| `geq*`, `glue*`, `smax*`, `limit*`, `width*`, `trans*`, `dyn*` | the effects: `x.c` is the audio part, `x_ui.c` its pages and parameters, `.s` the inner loops |
| `meter*` | the two screens. `meter_tables.py` writes `meter_tables.h` |
| `splash*` | the boot animation. `splash_art.py` draws the ham and writes `splash_art.h` |
| `ui.c`, `ui.h` | what the pages share: parameter set-up, defaults, clicks that tolerate a nudge |
| `os102.h` | the OS functions we call |
| `emac.h`, `log2.h` | multiply and decibel helpers |
| `health.s` | the load meter |

[os102.md](os102.md) explains the addresses.

## Effects

An effect is a function called once per block of 32 frames, 1,500 times a second:

    void fx(int16_t *params, int32_t audio[32][2], int enabled);

It is called when switched off too, so that it can fade.

| Place | Was | Effect id | Now | Parameter ids | First word in `params` |
|---|---|---|---|---|---|
| Slot 1 | Bits | 3 | TRANSIENTS | 84-87 | 68 |
| Slot 2 | Warble | 6 | G-EQ | 117-124, 105-108 | 101, 89 |
| Slot 3 | Chorus | 2 | DYNAMIC EQ | 88-92 | 72 |
| Slot 4 | Delay | 0 | SONIC MAX | 93-99 | 77 |
| Slot 5 | Reverb | 1 | LIMITER | 101-104 | 85 |
| | Compressor | 5 | GLUE | 109-113, 115, 116 | 93 |
| | Bass focus | 7 | WIDTH | 125-128 | 109 |

Parameter ids 100 and 114 are the only free ones.

To change which effects there are: `EFFECTS`, `SOURCES`, `effect_patches` and `ICONS` in `build.py`, and the names, the `hidden` list, the `_init` calls and the guard in `slots.s`.

Things that are easy to get wrong:

- Full scale in an effect is 2^31, but the pages' 0 dB (`REFERENCE`) is 18.06 dB below it. Gain after the effects depends on VOLUME and OUTPUT GAIN.
- The OS glides `params` to new values over 16 ms and can stop just short of them. Round lists, and give 0 dB a small dead zone.
- OS functions return pointers in d0, but `m68k-linux-gnu-gcc` expects a0. Declare them as returning `uint32_t`.
- `trans_init` and `dyn_init` must run before `limit_init`, and `width_init` last, because other knobs borrow their feel from parameter 125.
- The OS doesn't save the EMAC registers at a task switch. The meters use them in the main task, so `meter_hooks.s` swaps them.

## Room

- **Time: none to spare in the audio interrupt.** The longest block on our unit is 79.2% with everything on. Stock is at 80.8%. Real cost is about 1.5 times digiemu's figure. Work that can wait belongs in the main task's idle loop, like the meters.
- Code: about 97 KB in what was warble's noise recording (`NOISE` in `build.py`), and 8 KB in the old effects' code.
- Delay: keep the total below about 5 ms. This is for live use.

## Presets

Stock presets don't say which effects they were made with. So a stored preset gets a mark in two spare bytes (48 and 49 of 304): 0xA600 plus one bit per effect. When a preset without an effect's bit is read, that effect gets its defaults and is switched off.

| Bit | Effect |
|---|---|
| 1 | G-EQ |
| 2 | GLUE in slot 4 (trial builds only, moved when read) |
| 4 | GLUE |
| 8 | SONIC MAX |
| 16 | LIMITER |
| 32 | WIDTH |
| 64 | TRANSIENTS |
| 128 | DYNAMIC EQ |

The first builds used 0xA5C0 plus the first six bits, and that is still read. All bits are taken, so another effect needs a new mark. If a knob's range changes, stored presets keep the knob's position and not its value.
