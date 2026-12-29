# Manual

- [The chain](#the-chain)
- [TRANSIENTS](#transients), [G-EQ](#g-eq), [GLUE](#glue), [WIDTH](#width), [DYNAMIC EQ](#dynamic-eq), [SONIC MAX](#sonic-max), [LIMITER](#limiter)
- [SPECTRUM and LOUDNESS](#spectrum-and-loudness)
- [Output level](#output-level)
- [MIDI and Overbridge](#midi-and-overbridge)

## The chain

The effects work like the stock ones: open them on the FLOW page or with the FX key, switch them on and off with YES+NO, and move them on FLOW. Hold the main encoder and turn it on an effect's page to jump to another.

A good order to start from: TRANSIENTS, HEAT, G-EQ, GLUE, WIDTH, DYNAMIC EQ, SONIC MAX, LIMITER. Keep the limiter last, because anything after it can raise the peaks again. HEAT also works well near the end.

- Many knobs also take a click, for the next step or a second setting. Turning a knob slightly while you push it does no harm.
- Pressing while turning moves in bigger steps, and NO + click resets a knob, as in stock.
- In all effects, 0 dB is the level where the stock IN and OUT bars of the effect pages were full. [Output level](#output-level) says where that ends up at the outputs.

## TRANSIENTS

![The TRANSIENTS page](images/transients.png)

Makes the start of each hit louder or softer, and the same for what follows it. It has no threshold: a hit counts by how far it stands out from the sound just before it, so it works the same at any volume. It adds no delay.

| Knob | Range |
|---|---|
| ATK (attack) | -100 to +100%: the first 20 ms or so of a hit, up to 12 dB softer or louder |
| SUS (sustain) | -100 to +100%: what follows a hit, up to 12 dB softer or louder |
| OUT | -12 to +12 dB |
| MIX | 0 to 100% |

- At 0 on ATK, SUS and OUT the sound passes bit for bit.
- The display shows the last four seconds: spikes up are louder, down is quieter, with dots every 6 dB. UP and DOWN are the most in the last two seconds, without OUT.

On a full mix, tested with a made-up loop of kick, snare, hats, bass, chords and melody:

- It mostly reacts to the kick and snare. With ATK at +50% both get about 6 dB, the hats under 1 dB, and between the hits it leaves the sound alone.
- **It turns the whole mix up or down, not only the drums.** The bass and chords under a kick move with it. So on a full mix start small, around 10 to 30%. On drums alone you can go further.
- Without drums, it reacts to the start of bass and melody notes instead.
- SUS up brings out the room and the tails, and evens out the level. SUS down makes a loop tighter.

Keep it early in the chain, before the compressors flatten the hits. For a softer kick click before GLUE, try ATK at -20%. For more punch, try +20% and watch how much more the limiter works.

## G-EQ

![The G-EQ page](images/g-eq.png)

A four-band EQ after the SSL G series.

- **Page 1:** one knob per band (LF, LMF, HMF, HF). It opens on gain, -15 to +15 dB. **Click a knob** to change it to that band's frequency, and click again to go back.
- **Tap YES** on page 1 to change all four at once: to frequency, or back to gain if any knob is showing its frequency.
- **NO + click the main encoder** sets all four gains to zero. Frequencies, widths and types stay.
- **Page 2** (main encoder, as on other two-page effects): low band shelf / bell / HPF, LMF width, HMF width, high band shelf / bell. Turn or click for the types.
- With the low band on HPF, its frequency knob sets the corner (12 dB per octave) and its gain knob does nothing.

| Band | Range |
|---|---|
| LF | 30 to 450 Hz |
| LMF | 200 Hz to 2.5 kHz, Q 0.5 to 3 |
| HMF | 600 Hz to 7 kHz, Q 0.5 to 3 |
| HF | 1.5 to 16 kHz |

## GLUE

![The GLUE page](images/glue.png)

A bus compressor after the SSL G series, with the knobs where the stock compressor had them.

| Page 1 | Range |
|---|---|
| THR | -40 to 0 dB |
| ATK | 0.1, 0.3, 1, 3, 10, 30 ms |
| REL | 0.1, 0.3, 0.6, 1.2 s, Auto |
| MUP (make-up) | 0 to +15 dB |

| Page 2 | Range |
|---|---|
| RATIO | 2:1, 4:1, 10:1 |
| (empty) | |
| SC HPF | Off, 60, 90, 150 Hz: keeps the kick from pumping the mix |
| MIX | 0 to 100% |

- Click ATK, REL, RATIO or SC HPF for the next step. Turning works too.
- Auto release is quick after a short hit and slow after a long squeeze.
- The needle shows gain reduction from 0 (right) to 20 dB (left), with the number beside it. The curve shows output against input, and the dot is the sound right now. With MIX below 100%, the needle still shows what the compressor itself does.
- On the tested unit, a hot signal starts to show reduction with THR at about -13, and 2 to 4 dB of reduction (4:1, 10 ms, Auto) needs about -23, or -17 with HEAT before GLUE. The curve covers -42 to +6 dB.
- Default is -20 dB, 10 ms, Auto, 2:1, no make-up.

## WIDTH

![The WIDTH page](images/width.png)

Stereo width in three bands. Only the difference between left and right is changed, so what you hear in mono stays exactly the same, and nothing is delayed.

| Knob | Range |
|---|---|
| MONO | Off, 60, 90, 120, 150, 200, 250 Hz: the bass below this is mono (12 dB per octave) |
| MID | 0 to 200%: width between MONO and SPLIT |
| HIGH | 0 to 200%: width above SPLIT |
| SPLIT | 1, 1.5, 2, 3, 4, 6 kHz: where the mids end and the highs begin (gentle, 6 dB per octave) |

- 0% is mono, 100% leaves the band as it is, 200% doubles the difference between left and right.
- Click MONO or SPLIT for the next step.
- With MONO off and both widths at 100%, the sound passes bit for bit.
- Default is MONO 120 Hz, MID 100%, HIGH 100%, SPLIT 3 kHz, so switching it on only makes the bass mono.
- The shape shows the width from 20 Hz to 20 kHz: a thin line is mono, the dots are 100%, the full height is 200%.
- CORR shows how alike left and right are after WIDTH: +1 is mono, 0 is unrelated. Negative numbers mean likely phase cancellation issues.
- It can't make a mono sound wide. There has to be some stereo to widen.

Set MONO by ear, then HIGH a little above 100% and MID close to 100%. Keep it before the limiter, because widening raises the peaks.

## DYNAMIC EQ

![The DYNAMIC EQ page](images/dynamic-eq.png)

Listens to one band of the sound and turns only that band down when it gets loud, or up if you choose. The rest is left alone, and it adds no delay.

| Knob | Range |
|---|---|
| FREQ | 30 Hz to 16 kHz: the middle of the band |
| WIDTH | 0.25 to 4 octaves |
| THR | -60 to 0 dB: the level in the band where it starts |
| RANGE | -12 to +12 dB: the most it does. Below 0 it turns loud moments down, above 0 it turns them up |
| SPEED (click THR) | attack/release in ms: 0.5/40, 2/80, 5/150, 15/300, 40/600 |

- Click THR to change it into SPEED, click again to go back.
- For every 3 dB above THR it does 2 dB, until RANGE is reached.
- At RANGE 0, or while the band stays below THR, the sound passes bit for bit.
- On the page, the dots are the most it can do and the line is what it does now. BAND is the level in the band, GAIN what it does to it.

To set it up:

1. Set FREQ and WIDTH, and play. Read BAND at the loud moments and set THR a little below it: THR starts at 0 dB, where it does almost nothing.
2. To find a problem spot, set RANGE to +12 and THR to -60, sweep FREQ, then set RANGE back below 0.

Starting points:

| For | FREQ | WIDTH | RANGE | SPEED |
|---|---|---|---|---|
| Harsh synths or snare | 3 kHz | 1.5 | -4 | 5/150 |
| Sharp hats | 10 kHz | 2 | -4 | 0.5/40 |
| Boomy kick or bass | 55 to 120 Hz | 1 | -4 | 15/300 |

## SONIC MAX

![The SONIC MAX page](images/sonic-max.png)

An enhancer after the BBE 822A Sonic Maximizer. 

| Page 1 | Range |
|---|---|
| PRC (process) | 0 to 10: how much top it adds, at most 12 dB for a dull sound and 6 dB for a bright one |
| LOW (low contour) | 0 to 10: up to 9.5 dB below about 150 Hz |
| FROM | where the top starts: 1.2, 2.4 or 4.8 kHz (the 822A has 1.2) |
| OUT | -12 to +12 dB |

| Page 2 | Range |
|---|---|
| PHASE | 0 to 100%: holds the lows and mids back so the top arrives first |
| SPEED | Slow, Mid, Fast: how quickly the process follows the music |
| SAT | 0 to 100%: soft saturation. Quiet sounds keep their level, peaks get rounded |

- Click FROM or SPEED for the next step.
- **PHASE at 0 adds no delay at all.** At 100% the lows come out about 2.3 ms late and mids about 0.4 ms late. The original goes to 200%; this one stops at 100% because it is for live use.
- The curve and the figures show the two boosts right now. The top moves with the music. The three bars are the levels of the bands, -48 to 0 dB, with 0 dB as on GLUE.
- It starts at PRC 4.0, LOW 3.0, FROM 1.2 kHz, OUT 0 dB, no phase, Mid, no saturation.

**Match the loudness with OUT**, or it will always seem better. It boosts the top and bottom, so watch the level into whatever comes after it.

## LIMITER

![The LIMITER page](images/limiter.png)

A true-peak limiter, to catch what the compressors before it are too slow for, such as the first milliseconds of a kick. It delays the sound by up to 2 ms, so the gain is already down when the hit arrives. It also measures the peaks between the samples. Anything still above the ceiling is cut off.

| Knob | Range |
|---|---|
| GAIN | 0 to +12 dB, before the ceiling |
| CEIL | -12 to 0 dB |
| REL | Auto, 20, 50, 100, 200, 400 ms |
| LOOK | 0.5, 1 or 2 ms: how far it looks ahead, and so its delay |

- Click REL or LOOK for the next step.
- **LOOK is the whole delay**, and there is none while the limiter is off. With SONIC MAX's PHASE at 100% the maximum delay is 4.3ms for both together.
- The more LOOK, the softer the gain reduction 0.5 ms gives a harder edge.
- REL on Auto lets go in about 0.1 s after a single hit and slower after a long squeeze. The short fixed times are louder but roughen low notes: 6 dB off a steady 50 Hz tone gives 3% distortion at 20 ms, 0.8% at 100 ms and 0.3% on Auto.
- The display shows the last four seconds of gain reduction, hanging from the top, with dots every 3 dB. GR is the reduction now, MAX the most in the last two seconds.
- It starts at GAIN 0, CEIL -6.0 dB, REL Auto, LOOK 2 ms.

To set it up, play your material and turn CEIL down until the picture shows short spikes on the hits and nothing between them. Use GAIN only if you want it louder. Changing LOOK or switching the limiter on and off shifts the sound by up to 2 ms, faded over 5 ms, so not recommended to enabled/disable when live.

## SPECTRUM and LOUDNESS

They measure what goes to the outputs: after all effects, and after the preset's VOLUME and OUTPUT GAIN. 0 dB is the box's digital maximum, where it clips. They only look at the sound and add no delay.

| Press | On any page | On a meter screen |
|---|---|---|
| Hold YES (0.8 seconds) | SPECTRUM | SPECTRUM |
| Hold NO (0.8 seconds) | LOUDNESS | LOUDNESS |
| Tap YES | as always | change between the two |
| Tap NO | as always | go back to the page you came from |
| Push one of the four knobs | as always | start INT, LRA, TR.PEAK and the graph again |

- YES + NO, NO + knob and everything else work as before.
- On a meter screen, turning the four knobs or the main encoder does nothing, so nothing changes by accident. Buttons with a page of their own (FX, HEAT, MOD and so on) close the meter and open that page.
- The display doesn't dim or go to the screen saver while a meter is open. Close it when you leave the box on for hours.

### SPECTRUM

![The SPECTRUM screen](images/spectrum.png)

31 bars, a third of an octave each, from 20 Hz to 20 kHz. The dotted lines are at -12, -24, -36 and -48 dB. A mark stays at each recent peak for 1.5 s. Top right is the band that is loudest now.

### LOUDNESS

![The LOUDNESS screen](images/loudness.png)

| Figure | Meaning |
|---|---|
| Graph | Short-term loudness over the last 60 seconds, one pixel a second, from -26 to -2 LUFS. The solid line is the target, -14 LUFS, and the dots are 6 dB apart |
| M | Loudness now (momentary, 0.4 s) |
| INT | Integrated loudness since the last reset, without the silent parts |
| SHORT | Short-term loudness (3 s) |
| TR.PEAK | The highest true peak since the last reset |
| PLR | TR.PEAK minus INT |
| LRA | Loudness range since the last reset: how far quiet and loud passages are apart. It needs a minute or more to say much |
| CORR and the line | Stereo correlation: +1 is mono, 0 very wide, below 0 gets lost in mono |

Click an encoder to reset the history graph. It keeps measuring when the screen is closed.

The loudness follows ITU-R BS.1770 and EBU R 128. In tests it was within 0.2 dB of the exact figure, and it passes the EBU's gating and loudness range cases we ran. This is not a certified meter: a recording made after the volume knob and another converter can read differently by a fixed amount.

## Output level

VOLUME and OUTPUT GAIN are in SETTINGS, PRESET CONFIG, and belong to the preset. The stock setting is quiet. This is where the limiter's 0 dB (CEIL) ends up on the meters:

| VOLUME | OUTPUT GAIN | CEIL 0 dB reads |
|---|---|---|
| 100 | 0dB (default) | -18 dB |
| 127 | +12dB | +0.8 dB |
| **100** | **+18dB** (recommended) | 0 dB |

**Recommended: VOLUME 100 and OUTPUT GAIN +18dB, with the limiter's CEIL at -2 dB.** CEIL then reads the same as the meters, and the output warning stays off. YMMV: it's only a guide, so trust your ears and TR.PEAK.

- With either of the last two, keep the limiter on and last. CEIL -1 dB or lower doesn't clip.
- The OS's own output warning comes early, at -1.9 dB. To keep it quiet, set CEIL to -2 dB at 100 / +18dB, or -3 dB at 127 / +12dB. There is no hidden room above 0 dB.
- Turn your amp or mixer down before you raise them. Don't go higher than these: it clips hard.
- TR.PEAK at 0 or above means the output clips or is about to.
- To make it louder without clipping, use the limiter's GAIN.
- In analog mode there is no digital sound, so the meters show nothing new.

## MIDI and Overbridge

Every knob of the new effects has a CC and an NRPN number, listed in [MIDI](midi.md). PARAM INPUT in the MIDI settings must be on.

Overbridge can still see the box, but it has no awareness of the custom firmware, so none of its features really work.
