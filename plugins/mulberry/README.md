# Mulberry Delay

A delay plugin by **Myzel Audio** with eight machines, each modelled on how the original stores
sound: a clean digital memory, an early rack unit, a bucket-brigade chip, a 1-bit delta codec, an
oil-can drum, a magnetic drum, a tape loop and a studio tape deck. Each one darkens, wobbles and
bends in its own way when you change the time, and they'll all run away into feedback if you let
them.

![Mulberry](docs/screenshots/01-default.png)

**[Download](https://github.com/mtunix/myzel-audio/releases/latest)** · **[Manual](docs/MANUAL.md)** ·
[How to install](../../README.md#installing) · [All Myzel Audio plugins](../../README.md)

Free and open source (AGPLv3). VST3, CLAP and Standalone on Linux, macOS and Windows, plus LV2 on
Linux and AU on macOS, from one installer per system that holds every Myzel Audio plugin. Tested in
Reaper, Cubase and Logic Pro. In beta until 1.0: presets and saved sessions may change between
releases.

## The machines

| | Machine | What it models | Param A | Param B | Time change |
|---|---|---|---|---|---|
| 1 | **Clean** | Ideal memory | Glide | Reverse (off … full) | crossfade … glide |
| 2 | **Rack** | Early rack digital delay, gain-ranging converter | Bits (8–16) | Rate (6–20 kHz) | jump, 10 ms crossfade |
| 3 | **Bucket** | Bucket-brigade chip, filters, NE570 compander | Chip (1024–8192 stages) | Compander | the clock glides |
| 4 | **Delta** | 1-bit adaptive delta modulator around a bit memory | Memory (64k–512k bits) | Adapt (syllabic … instant) | the clock glides |
| 5 | **Oil Can** | Electrostatic drum in oil | Brushes (1–5) | Oil (new … old) | the belt slips |
| 6 | **Drum** | Magnetic drum, four contact-free heads at quarters of Time | Heads (15 combinations) | Swell (feedback from every head) | the heavy drum glides |
| 7 | **Loop** | Tape loop with three playback heads | Heads | Wear | the motor bends every echo |
| 8 | **Reel** | Studio tape deck, sliding head | Speed (7.5 / 15 / 30 ips) | Bias | the head slides |

## Controls

**Time** (ms, or a note value with **Sync**) with **Tap** and **Hold** · machine keys ·
**Feedback** (0–120 %: above 100 %, in the hatched RUN zone, the echoes keep growing until the
machine distorts and holds them) with **Clear** under it (empties the echoes at once,
automatable for a footswitch) · **Drive** · **Wobble** · **Diffuse** · **Low Cut / High Cut**
(in the loop) ·
**Param A / B** (relabelled per machine) · **Mode** (Single, Dual, Ping-Pong, Pattern) with
its own knob (Width, Right time or Steps) · **Mix** (pedal law) · **Output** · **Duck** · **Wet**
· the echo map (the repeats of a click, a beat grid, the Pattern step editor) · **ADVANCED**:
Groove, Feel, Width, Cross-feed, Step Pan, Wobble rate and shape, Noise, Circuit (Drive's), Trails, Duck settings,
BPM, Hold mode. Header: presets (52 factory), Bypass (with trails), A/B, undo/redo, the view
switch and ⚙ (mix lock, window size). A studio view shows every control at once with exact
typed values and meters.

![Mulberry studio view](docs/screenshots/20-studio-default.png)

## For developers

How it's built, building, testing and references. Setup for the whole repository: [DEVELOPMENT.md](../../DEVELOPMENT.md).

### How it's built

- **Zero latency, always.** Mono → mono, mono → stereo and stereo → stereo.
- **Machines model their medium.** Tape heads are tracked by position on the tape (exact
  Doppler), with a Jiles–Atherton core at 8× in the loop and Bertram's gap, spacing and
  thickness losses at the instantaneous speed. Every saturating stage is oversampled so its
  aliases stay below −80 dBc; Drive feeds the loop through a fitted model of one of Umber's
  circuits (`src/dsp/drive/NOTES.md`), at constant loudness. Clean adds its limiting after the fact, on
  a linear-phase path, so its repeats stay exact. The bucket chip is a Holters–Parker clocked
  model with its filters, image aliasing and an NE570-style compander. The rack unit converts
  at its own clock with a gain-ranging converter. The delta codec encodes every repeat again,
  one bit per tick of its own clock, in the same clocked model. See each machine's `NOTES.md` under
  `src/dsp/machines/`.
- **One tap plan for four modes** (`src/dsp/TapPlan.h`): reads with fractions, offsets and
  weights into feedback and output buses; routing changes crossfade, weight changes ramp.
- **Trails everywhere.** Two slots, each with all eight machines: a machine or preset change moves
  the input to the fresh slot while the old one rings out (never running away).
- **Measured, not guessed.** Every machine runs the same gates (`tests/support/MachineGates.h`):
  echo time, per-repeat loss against the prediction, level, AES6 flutter, glide clicks, THD,
  aliasing, square-wave stress, trail decay at ≤ 100 %, the runaway above, Hold drift, silence,
  sample-rate invariance and CPU. Python references validate the tape Doppler, the tape losses
  and the bucket chip. `tools/measure` prints the numbers; `PLAN.md` keeps the status.
- **Golden-file regression tests** for every machine × mode; a missing golden file, or one of
  another length, fails.

### Building

From the repository root (`../..`); dependencies: [DEVELOPMENT.md](../../DEVELOPMENT.md).
`-DMYZEL_PLUGINS=mulberry` builds only Mulberry:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS=mulberry
cmake --build build
```

Plugins land in `build/plugins/mulberry/Mulberry_artefacts/Release/{VST3,CLAP,LV2,Standalone}`.
`tools/package.sh mulberry build` builds a release tarball in `dist/` with an `install.sh`.

### Testing

```sh
ctest --test-dir build/plugins/mulberry --output-on-failure        # every Mulberry suite
build/plugins/mulberry/tests/MulberryTests                         # tap plan, chain, processor, parameters, presets, blocks, golden files
build/plugins/mulberry/tests/MulberryTests_reel                    # one machine's gates (likewise _clean, _rack, _bucket, _delta, _oilcan, _drum, _loop)
build/plugins/mulberry/tests/MulberryTests_delta "[.perf]"         # Delta's CPU at the defaults and at the 2 MHz clock cap
MULBERRY_DUMP_DIR=/tmp/d build/plugins/mulberry/tests/MulberryTests_delta "*Python*" && python3 plugins/mulberry/tests/machines/delta/validation/delta_reference.py /tmp/d
build/plugins/mulberry/tests/MulberryTests_drive                   # the Drive stage alone
build/plugins/mulberry/tools/MulberryMeasure all                   # every gate of every machine (Drive on every circuit), with CPU
build/plugins/mulberry/tools/MulberryMeasure loop --quick          # one machine, without the long gates, on its own Drive circuit only
build/plugins/mulberry/tools/MulberryMeasure drum --only flutter   # one group of gates (--help: every group and option)
build/plugins/mulberry/tools/MulberryFit report                    # the Drive fits against Umber's circuits
build/plugins/mulberry/tools/MulberryFit fit plugins/mulberry/src/dsp/drive/DriveTables.h [desk]   # refit (all, or one), recalibrate (a sound change)
xvfb-run -a build/plugins/mulberry/tools/MulberryUiSnapshot_artefacts/Release/MulberryUiSnapshot /tmp/snap   # every scene, for review
tools/release.py screenshots mulberry --build build                # the committed screenshots, through oxipng
xvfb-run -a build/plugins/mulberry/tools/MulberryUiSnapshot_artefacts/Release/MulberryUiSnapshot /tmp/snap --selftest
xvfb-run -a tools/pluginval.sh mulberry build                      # pluginval, strictness 10
MULBERRY_UPDATE_GOLDEN=1 build/plugins/mulberry/tests/MulberryTests "[golden]"   # re-record after an intended sound change
```

Python references (numpy, scipy): `tests/machines/loop/validation/` (tape losses, shelf and gap
fits, Doppler), `tests/machines/bucket/validation/hp_reference.py` (an independent
Holters–Parker BBD) and `tests/machines/delta/validation/delta_reference.py` (the delta codec in
the hardware order: encoder, bit memory, a second decoder; ctest runs it where Python 3 has NumPy).

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option. The
bundled Inter font is under the SIL Open Font License (see `common/ui/assets/fonts/`).
