# Agate Sampler

A sampler by **Myzel Audio**. Drop one sound and play it, slice it or loop it; drop a folder and
Agate maps it across the keys, finds each file's pitch, stacks the velocity layers by loudness and
loops what sustains. The key map, the zone list and the waveform stay in view and editable in one
window.

**Status: in development (M1, the engine).** The plugin builds in every format as an instrument and
plays instruments: the sample player, the streaming store, the voices and the engine run in the
processor, the session carries the `.agate` document, and CLAP note IDs, expressions, chokes and
per-note macro modulation reach the voices. Instruments are built in code or opened from `.agate`
files so far; the editor is JUCE's generic one until M4. The plan, the references and every gate:
[PLAN.md](PLAN.md); how Agate meets each host format: [src/plugin/NOTES.md](src/plugin/NOTES.md).

Formats: VST3, CLAP, LV2, Standalone (Linux first; Windows/macOS build unsigned in CI).
Licence: AGPLv3. Third plugin of the tools lane after [Halite](../halite) and [Basalt](../basalt);
sibling of [Umber](../umber), [Cerulean](../cerulean), [Mulberry](../mulberry),
[Viridian](../viridian) and [Inkcap](../inkcap).

## Controls

Frozen from M0 (src/plugin/NOTES.md, *Parameters*), in the host's order. They are the instrument's
own values; groups and zones add their offsets on top (src/plugin/NOTES.md, *How the parameters
combine*):

**Volume** (−∞, −60 … +12 dB) · **Pan** (L 100 … C … R 100) · **Tune** (±24 semitones, in cents) ·
**Glide** (Off, up to 5 s) · **Poly Mode** (Poly, Mono, Legato) · **Macro 1 … 8** (0 … 100 %) ·
**Filter 1** and **Filter 2 Cutoff** (20 Hz … 20 kHz, default 20 kHz) and **Resonance**
(0 … 100 %) · **Amp Attack** (0 … 20 s, default 0), **Decay** (0 … 20 s, default 500 ms),
**Sustain** (0 … 100 %, default 100 %), **Release** (0 … 20 s, default 150 ms) · **Quality**
(Draft, Standard, High; offline renders use the Render tier).

Zone and group settings, the voice limit and everything else an instrument holds are instrument
data, saved in the `.agate` document, never host parameters: their number changes with every
instrument. The macros are how a zone setting is automated.

Buses: MIDI in; **Record** (stereo audio input for the recorder, off by default); **Main** (stereo
out) and **Out 2 … Out 9** (stereo auxiliary outs, off by default).

## Building

From the repository root (see [DEVELOPMENT.md](../../DEVELOPMENT.md)):

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS=agate
cmake --build build
```

Plugins land in `build/plugins/agate/Agate_artefacts/Release/` (VST3, LV2, CLAP, Standalone).

## Testing

```sh
ctest --test-dir build/plugins/agate --output-on-failure        # every Agate suite
build/plugins/agate/tests/AgateTests                            # the processor with every area: parameters, buses, state, allocation, integration
build/plugins/agate/tests/AgateTests "[parameters]"             # the frozen IDs, order, names, ranges, mappings, defaults, choice lists, read-outs
build/plugins/agate/tests/AgateTests "[buses]"                  # Record off or stereo, Main stereo, each aux off or stereo
build/plugins/agate/tests/AgateTests "[silence]"                # every output silent at every layout, rate and block size, notes arriving
build/plugins/agate/tests/AgateTests "[state]"                  # session round trips, the instrument document kept, older, foreign and damaged state
build/plugins/agate/tests/AgateTests "[realtime]"               # no allocation in processBlock: notes, automation, an instrument playing, streaming, CLAP events
build/plugins/agate/tests/AgateTests "[integration]"            # the areas together: identity to the bit, state with an instrument, .agate files, missing samples, CLAP
AGATE_DEMO_WAV=/tmp/demo.wav build/plugins/agate/tests/AgateTests "[demo]"   # the VSCO demo instrument; the env var keeps its render
build/plugins/agate/tests/AgateTests_<area>                     # one area alone: interfaces, player, stream, voice, engine, formats, flex (Bungee smoke test)
build/plugins/agate/tests/AgateTests "[gates]"                  # Gates 1-7 through the real engine and processor on CI's reduced grids
build/plugins/agate/tests/AgateTests "[golden]"                 # Gate 7's goldens per tier (AGATE_UPDATE_GOLDEN=1 re-records: intended sound changes only)
build/plugins/agate/tests/AgateTests "[measure]"                # AgateMeasure's measurements on known answers
build/plugins/agate/tests/AgateTests "[manual]"                 # no manual until M5: the embedded one is empty and every lookup comes back empty
build/plugins/agate/tests/AgateTests "[.slow]"                  # the full grids (minutes)
AGATE_PERF_CPU=4 build/plugins/agate/tests/AgateTests "[.perf]" # Gate 12, the measuring thread on one P-core of the reference machine
xvfb-run -a tools/pluginval.sh agate build 10 vst3,lv2          # pluginval, strictness 10, VST3 and LV2
```

`AgateMeasure` (built with `MYZEL_BUILD_TOOLS`, in `build/plugins/agate/tools/`) prints every
gate's rows with their numbers:

```sh
build/plugins/agate/tools/AgateMeasure all                      # identity, aliasing, passband, clicks, seams, determinism: the full grids
build/plugins/agate/tools/AgateMeasure clicks --quick           # one gate on CI's grid
build/plugins/agate/tools/AgateMeasure stream                   # Gate 6, paced in real time (60 s nominal); run it alone
build/plugins/agate/tools/AgateMeasure perf --cpu 4             # Gate 12, cycles per voice (the measuring thread on a P-core; void above load 2);
                                                                #   64 voices streaming from .cache/agate/perf, unpinned
taskset -c 4 build/plugins/agate/tests/AgateTests_voice "[.perf]"  # the voice DSP's components alone (voice NOTES, Cost)
build/plugins/agate/tools/AgateMeasure selftest                 # the measurements on known answers
build/plugins/agate/tools/AgateMeasure --help                   # every gate and option (--rate, --jobs, --tsv, --dump, --update-golden ...)
```

An area's target compiles that area's sources (`src/dsp/<area>`, or `src/formats`) and those of
the areas it builds on (`tests/CMakeLists.txt`), without the processor; it appears once its test
folder has a source file (reconfigure after adding the first one).

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option.
