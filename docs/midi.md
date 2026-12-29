# MIDI

Every knob of the new effects can be controlled over MIDI. Each one took over the number of a stock setting, so a controller map made for the stock effects now moves something else.

## Set it up

In the box's MIDI CONFIG:

- **PORT CONFIG > PARAM INPUT: on.** It is off by default, and nothing below works until you switch it on.
- **PORT CONFIG > INPUT FROM:** the port you use, MIDI or USB.
- **CHANNELS > MIDI CH FX:** the channel for the CCs below. Default 2.
- **CHANNELS > MIDI CH MAIN:** the channel for HEAT and everything else, and for **all** NRPNs, including the ones below. Default 1.

To have the knobs send too, set ENCODER DEST to INT + EXT. PARAM OUTPUT chooses CC (the default) or NRPN.

## The new effects

CCs go to MIDI CH FX, NRPNs to MIDI CH MAIN. The NRPN column is MSB / LSB. Numbers belong to the effect, so moving it in the chain changes nothing.

### TRANSIENTS

| Knob | CC | NRPN | Values |
|---|---|---|---|
| ATK | 88 | 2 / 88 | 64 is 0% |
| SUS | 89 | 2 / 89 | 64 is 0% |
| OUT | 90 | 2 / 90 | 64 is 0 dB |
| MIX | 91 | 2 / 91 | 0 to 127 |

### G-EQ

| Knob | CC | NRPN | Values |
|---|---|---|---|
| LF gain | 28 | 2 / 28 | 64 is 0 dB |
| LMF gain | 29 | 2 / 29 | 64 is 0 dB |
| HMF gain | 30 | 2 / 30 | 64 is 0 dB |
| HF gain | 31 | 2 / 31 | 64 is 0 dB |
| LF frequency | 32 | 2 / 32 | 0 to 127 |
| LMF frequency | 33 | 2 / 33 | 0 to 127 |
| HMF frequency | 34 | 2 / 34 | 0 to 127 |
| HF frequency | 35 | 2 / 35 | 0 to 127 |
| Low band type | 16 | 2 / 16 | 0 shelf, 1 bell, 2 HPF |
| LMF width | 17 | 2 / 17 | 0 to 127 |
| HMF width | 18 | 2 / 18 | 0 to 127 |
| High band type | 19 | 2 / 19 | 0 shelf, 1 bell |

### GLUE

| Knob | CC | NRPN | Values |
|---|---|---|---|
| THR | 20 | 2 / 20 | 0 to 126, see the note below |
| ATK | 21 | 2 / 21 | 0 to 5: 0.1, 0.3, 1, 3, 10, 30 ms |
| REL | 22 | 2 / 22 | 0 to 4: 0.1, 0.3, 0.6, 1.2 s, Auto |
| MUP | 23 | 2 / 23 | 0 to 127 |
| RATIO | 24 | 2 / 24 | 0 to 2: 2:1, 4:1, 10:1 |
| SC HPF | 26 | 2 / 26 | 0 to 3: Off, 60, 90, 150 Hz |
| MIX | 27 | 2 / 27 | 0 to 127 |

### WIDTH

| Knob | CC | NRPN | Values |
|---|---|---|---|
| MONO | 115 | 2 / 115 | 0 to 6: Off, 60, 90, 120, 150, 200, 250 Hz |
| MID | 116 | 2 / 116 | 64 is 100% |
| HIGH | 117 | 2 / 117 | 64 is 100% |
| SPLIT | 118 | 2 / 118 | 0 to 5: 1, 1.5, 2, 3, 4, 6 kHz |

### DYNAMIC EQ

| Knob | CC | NRPN | Values |
|---|---|---|---|
| FREQ | 102 (fine: 36) | 2 / 102 | 0 to 127 |
| WIDTH | 103 (fine: 37) | 2 / 103 | 0 to 127 |
| THR | 104 | 2 / 104 | 0 to 127 |
| RANGE | 105 | 2 / 105 | 64 is 0 dB |
| SPEED | 106 | 2 / 106 | 0 to 4: 0.5/40, 2/80, 5/150, 15/300, 40/600 ms |

### SONIC MAX

| Knob | CC | NRPN | Values |
|---|---|---|---|
| PRC | 107 (fine: 39) | 2 / 107 | 0 to 127 |
| LOW | 108 | 2 / 108 | 0 to 127 |
| FROM | 111 | 2 / 111 | 0 to 2: 1.2, 2.4, 4.8 kHz |
| OUT | 109 | 2 / 109 | 64 is 0 dB |
| PHASE | 110 | 2 / 110 | 0 to 127 |
| SPEED | 112 | 2 / 112 | 0 to 2: Slow, Mid, Fast |
| SAT | 113 | 2 / 113 | 0 to 127 |

### LIMITER

| Knob | CC | NRPN | Values |
|---|---|---|---|
| GAIN | 12 | 2 / 12 | 0 to 127 |
| CEIL | 13 | 2 / 13 | 0 to 126, see the note below |
| REL | 14 | 2 / 14 | 0 to 5: Auto, 20, 50, 100, 200, 400 ms |
| LOOK | 15 | 2 / 15 | 0 to 2: 0.5, 1, 2 ms |

## Good to know

- **Where the last column shows 0 to 127,** the values cover the knob's whole range, which is in the [manual](manual.md).
- **Lists take only the values shown.** Anything higher is ignored, so limit the range on your controller, or most of its travel does nothing.
- **127 on GLUE's THR and the limiter's CEIL:** both start half a step off, and then CC 127 is ignored. Use 126, or send 127 as an NRPN.
- **Fine CCs** add in-between steps to three knobs. Send them after the main CC. NRPNs have fine steps too, with data entry LSB (CC 38).
- **There is no MIDI number** for switching an effect on or off, for the chain order, or for the SPECTRUM and LOUDNESS screens.
- CC 25 and CC 114 on the FX channel (stock's compressor side-chain source and delay mode) do nothing now.

## Everything else

HEAT, the filter and EQ, the envelope, LFOs, noise gate, preset volume and the CV and expression settings keep their stock numbers. They are in the MIDI appendix of [Elektron's manual](https://elektron.se/wp-content/uploads/2024/09/Analog_Heat_FX_User_Manual_ENG_OS1.01_240325.pdf). Skip its lists for bits, chorus, delay, reverb, compressor, warble and bass.

## How this was checked

The numbers were read from the firmware's own parameter list, and each CC and NRPN was sent to the full build in an emulator, over its DIN MIDI input. That hasn't been repeated on a real unit or over USB.

## Overbridge

Overbridge can still see the box, but it has no awareness of the custom firmware, so none of its features really work.
