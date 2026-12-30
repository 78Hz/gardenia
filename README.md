# GARDENIA

![GARDENIA's screens](docs/img/screens.png)

A through-zero FM polysynth for the M-VAVE FM-1, after the voice architecture of Frap Tools' Magnolia. Eight voices,
two parts, 32 factory sounds, 54 of your own. Built on [fm1-base](https://github.com/charlesvestal/fm1-base), as
[MASQUE](https://github.com/78Hz/masque) and [KIST](https://github.com/78Hz/kist) are.

GARDENIA is an independent project, not made, endorsed or supported by Frap Tools. It holds none of their code, sounds,
artwork or text: it was written from what they publish about how the instrument works.

**Status: never run on an FM-1.** It passes its tests on a computer. Take a whole-flash backup before you install it.

## What follows Magnolia, and what doesn't

| | Magnolia (as published) | GARDENIA |
|---|---|---|
| Voices | 8, analog | 8, digital (fewer if the FM-1 runs short of time) |
| Oscillator 1 | sine > triangle > square > saw, linear through-zero FM from oscillator 2's sine, flip sync, fold, smooth FM | the same, at 4x the rate |
| Oscillator 2 | the same waves, harmonics / pulse width, fine, Hz | the same |
| Mixer | three levels, saturates past about 2 o'clock | the same, from 75 of 99 |
| Filters | 18 dB high-pass into 24 dB low-pass, both resonant, linear FM | the same |
| Envelopes | 3, DAHDSR, looping, 5 s or 20 s | the same |
| LFOs | 3, six shapes run together, five modes | the same |
| Modulation | 16 sources, 38 destinations, 64 slots a part | those 16 and MPE timbre; 12 slots a part |
| Polymove | a random value per voice and destination | the same, called SCATTER |
| Parts | single, morph, dual, split | the same; morph runs per voice |
| Arpeggiator, sequencer | per part; 16 steps, 4 slots | the same |
| Effects | distortion, two of (2 choruses, 2 delays) | the same kinds, my own designs |
| Not here | chord mode, two physical expression pedals, 200 memories | CC 11 and CC 4 stand in for the pedals |

**Guesses.** Frap Tools does not publish these, so they were set by reasoning and measurement, not matched to a
Magnolia: how many hertz of FM the knob gives (0..7 kHz here), how hard the folder drives (x1..x8), the filters'
saturation, the distortion's curve, every effect's voicing, and the unison's detune. If you have access to a Magnolia,
these are the numbers to tune: `dev`, `fg` and the `csat` calls in `dsp/engine.c`, `dsp/fx.c` for the rest.

## Playing it

| Control | What |
|---|---|
| HOME | FM, FOLD, LPF, MORPH on K1..K4; again: edit part A or B |
| SEL | oscillator 1, oscillator 2, mixer, filter |
| ENV, LFO | the three envelopes; the three LFOs |
| EDIT | voice, matrix, program (single / morph / dual / split) |
| FX | drive and effect 1; effect 2 |
| ARP | the arpeggiator; again: HOLD |
| SEQ | the sequencer; again: the next slot |
| REC | play keys into the sequence, SEQ for a rest, REC to end |
| PLAY | starts and stops the sequencers |
| GLO | setup, tuning |
| SAVE | the write page; again: does what K4 says |
| SELECT | every row of every page |
| ALGORITHM | the MACRO (on the matrix page: the row) |
| PRESETS | P00..P31, then U00..U53 |
| OCT- / OCT+ | the keys' octave; both: back to 0 |

The keys play velocity, and pressing harder is aftertouch (TOUCH in the matrix). MIDI comes in over USB and the TRS
jack, with MPE. The CC numbers are in `CCMAP` in `app.c`; CC 74 is the low-pass, CC 15 the FM, CC 12 the morph.

## Building

    git clone --recursive https://github.com/78Hz/gardenia
    python3 fm1-base/tools/build.py . --host                    # the simulator
    build/host/gardenia_host tests/host/basic.txt build/host     # its scripted test, with screenshots
    tools/build_tools.sh && build/engine_test                   # the engine's tests; every sound in build/wav/
    JIELI_TOOLCHAIN=... AC79_SDK=... python3 fm1-base/tools/build.py .   # the firmware: build/gardenia.fwsc

Every push to main builds the firmware on GitHub (the `firmware` artifact of the Build run), as MASQUE's does.

## Installing

Install `gardenia.fwsc` with FM-1 Manager ([manager/](manager/)), or `python3 fm1-base/tools/fm1_install.py FILE`. Take a
whole-flash backup first. To go back, install M-VAVE's `FM-1.fwsc` the same way.

## Not yet known

- **The load on the FM-1.** On a computer it costs less than MASQUE's ten voices (5.0 % against 8.1 %, without vector
  instructions). The SETUP page shows the real load; if the render runs long, it drops a voice.
- **The sound through the FM-1's own outputs**, and whether the factory sounds please: they were set by measurement.

## Licence

[Mozilla Public License 2.0](LICENSE), as fm1-base. The tuning and MIDI/MPE code come from KIST and MASQUE.
