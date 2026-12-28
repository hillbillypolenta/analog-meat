# Installing

## Before the first install

1. **Have a DIN MIDI interface ready.** If the OS doesn't start, the only way back is the startup menu, and it takes MIDI IN only, not USB.
2. **Back up your presets** with Elektron Transfer: EXPLORE page, drag them to MY COMPUTER.
3. **Practise the recovery with the stock file** while everything still works:
   1. Connect the interface's MIDI OUT to the +FX's MIDI IN.
   2. Hold ACTIVE while powering on. The startup menu appears.
   3. Press MOD for OS UPGRADE. **Avoid HEAT (erases all presets) and FX (factory reset).**
   4. In Transfer: CONNECTION page, "go to the SYSEX TRANSFER page", "OS Upgrade via device startup menu", then choose the stock OS 1.02 file.

   If that fails with a checksum error, use Elektron's C6 with a 50 ms delay between messages. One owner reported that this solved it.

   Don't install a modified file until this has worked once.

## Install

1. Turn speakers and headphones down.
2. Connect USB. On the +FX: SETTINGS > SYSTEM > USB CONFIG > USB MIDI.
3. In Transfer's CONNECTION page, choose the +FX for MIDI IN and MIDI OUT.
4. Drop your `analog-meat.syx` on the DROP page and press YES on the +FX.
5. Leave it powered until it has restarted by itself.

If Transfer refuses the file or freezes, use the startup menu with the same file.

The OS still calls itself 1.02. The boot animation tells you which one you have.

## Your presets

- Stock presets load, with every new effect switched off and at its defaults. Heat, the filter, modulation and the rest of the preset stay.
- The settings of the seven replaced effects are not carried over. Where a preset used bass focus, switch WIDTH on and set MONO. Modulation aimed at a replaced effect is dropped, so it can't move a new one by surprise.
- A stored preset only changes when you save it.

## Going back to stock

Install the stock file the same way, then restore your backup. Presets saved with Analog Meat hold the new effects' settings where stock looks for the old ones.

## Measuring the load

`tools/healthlog.py` (Windows, Python 3.8 or newer, nothing else to install) shows how busy the unit is and writes a `.csv`.

1. On the +FX, set INPUT FROM in the MIDI port settings to MIDI+USB or USB.
2. Close Transfer, Overbridge, your DAW and browser tabs that use MIDI.
3. Run `python tools/healthlog.py`. Type a note and press Enter to mark what you are doing. Ctrl+C stops and prints a summary.

- `audio max` is the longest single audio block. At 100% the sound breaks up, so this is the one to watch.
- `lost blocks` should stay at 0, apart from an occasional 1 followed by -1 when a reading lands between two blocks.
- `CPU` includes screen, knobs and MIDI. The meters only use idle time, and that counts as idle.

On our unit, playing music with every effect set and SPECTRUM open: 73.5% on average, 79.2% for the longest block, none lost. Stock OS 1.02: 75.6% and 80.8%.

The meter can only read. It can't change anything on the +FX.
