# Agate Sampler

A sampler by **Myzel Audio**. Drop one sound and play it, slice it or loop it; drop a folder and
Agate maps it across the keys, finds each file's pitch, stacks the velocity layers by loudness and
loops what sustains. The key map, the zone list and the waveform stay in view and editable in one
window.

![Agate](docs/screenshots/map-01-default-dark.png)

**[Download](https://github.com/mtunix/myzel-audio/releases/latest)** (from the first release on) · **[Manual](docs/MANUAL.md)** ·
[How to install](../../README.md#installing) · [All Myzel Audio plugins](../../README.md)

In beta until 1.0: instruments and saved sessions may change between releases. What is in this
version and what is not yet verified: [release notes](docs/RELEASE_NOTES.md).

**Status: 0.1.0 prepared, not yet released (M5, Ship: the manual, the release notes, the factory
content pack, clap-validator and pluginval done, every timed gate measured at a load average of 2 or
less; the listening pass, host runs, CI on Windows and macOS and the release itself open).** The plugin builds in every format as an instrument and
plays instruments: the sample player, the streaming store, the voices, Flex time-stretch and the
engine run in the processor, the session carries the `.agate` document, and CLAP note IDs,
expressions, chokes and per-note macro modulation reach the voices. Drops (Chromatic, Optimized,
Velocity stack, Slice, Zone per note) analyse the files for root, layers, loops and crop; Quick's
four modes, Record and Drag MIDI build one-sound instruments. The editor shows all of it: Quick, the
key map, the waveform and the modulation matrix, with the groups, the zones and the browser beside
them and the instrument's controls below ([src/ui/DESIGN.md](src/ui/DESIGN.md)). The plan, the
references and every gate: [PLAN.md](PLAN.md); how Agate meets each host format:
[src/plugin/NOTES.md](src/plugin/NOTES.md).

Formats: VST3, CLAP, LV2, Standalone (Linux first; Windows/macOS build unsigned in CI).
Licence: AGPLv3. Third plugin of the tools lane after [Halite](../halite) and [Basalt](../basalt);
sibling of [Umber](../umber), [Cerulean](../cerulean), [Mulberry](../mulberry),
[Viridian](../viridian) and [Inkcap](../inkcap).

## The editor

| | |
|---|---|
| ![The key map, light](docs/screenshots/map-01-default-light.png) | ![Quick, Slice](docs/screenshots/quick-01-slice-dark.png) |
| The key map: four groups, each named by its number, the rules and zones of the one in focus | **Quick**: one sound sliced at its transients, the slices on the keys |
| ![The waveform](docs/screenshots/wave-01-loop-dark.png) | ![The modulation matrix](docs/screenshots/mod-01-matrix-dark.png) |
| **Wave**: a zone's loop, its seam and the Auto-loop candidates | **Mod**: the matrix and its envelope |
| ![The browser](docs/screenshots/sidebar-05-browser-dark.png) | |
| The **browser**: a folder's files with their root keys, three of them ready to drop | |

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
AGATE_M2_DEMO_DIR=/tmp/m2 build/plugins/agate/tests/AgateTests "[m2]"         # M2's demo: a folder on Optimized, a Quick Slice at 120 BPM with Flex
build/plugins/agate/tests/AgateTests "[build]"                  # drops, Quick, Record, the zone jobs, Render Flex with the real analysis on the corpus
build/plugins/agate/tests/AgateTests "[flex]"                   # Flex through the engine: identity when off, blocks, Render Flex, streaming, the cap, the steal order
build/plugins/agate/tests/AgateTests "[processor]"              # loads against operations, undo and Save; Save during a pending edit
build/plugins/agate/tests/AgateTests "[seams]"                  # a one-period X = 0 loop plays the unlooped file exactly
taskset -c 4 build/plugins/agate/tests/AgateTests "[.perf][seams]"  # that loop's cycles against the unlooped file (void above load 2)
build/plugins/agate/tests/AgateTests "[presets]"               # instruments as presets: folders, load and save, A/B, the header read
build/plugins/agate/tests/AgateTests "[gate11]"                # the session state: embedding, relocation, damaged and newer states
build/plugins/agate/tests/AgateTests "[browser]"               # the browser facade, the preview voice and Gate 13's back end
build/plugins/agate/tests/AgateTests "[sf2][fluidsynth]"       # SF2 renders against FluidSynth (skipped without it; known rows held)
build/plugins/agate/tests/AgateTests_<area>                     # one area alone: interfaces, player, stream, voice, engine, formats, flex, analysis, build
build/plugins/agate/tests/AgateTests_formats "[sfz]"           # one format: [sfz], [sf2], [multisample], [dspreset], [pack], [zip], [relink], [browser]
AGATE_SFZ_FUZZ=full build/plugins/agate/tests/AgateTests_formats "[sfz][fuzz]"   # every byte position (about 9 minutes)
build/plugins/agate/tests/AgateTests_presetkit                  # the shared preset kit's document kind on a stand-in host
build/plugins/agate/tests/AgateTests "[gates]"                  # Gates 1-7 through the real engine and processor on CI's reduced grids
build/plugins/agate/tests/AgateTests "[golden]"                 # Gate 7's goldens per tier (AGATE_UPDATE_GOLDEN=1 re-records: intended sound changes only)
build/plugins/agate/tests/AgateTests "[measure]"                # AgateMeasure's measurements on known answers
build/plugins/agate/tests/AgateTests "[manual]"                 # the embedded manual: anchors, a section, a row, every map entry and help ID
build/plugins/agate/tests/AgateTests "[.slow]"                  # the full grids (minutes)
AGATE_PERF_CPU=4 build/plugins/agate/tests/AgateTests "[.perf]" # Gate 12, the measuring thread on one P-core of the reference machine
xvfb-run -a tools/pluginval.sh agate build 10 vst3,lv2          # pluginval, strictness 10, VST3 and LV2
xvfb-run -a tools/clap_validator.sh agate build                 # clap-validator 0.4.1, every test (built with cargo on first use)
build/plugins/agate/tests/AgateTests "[editor][realtime]"       # 20 s of 64 streaming voices with the editor open: no allocation or lock on the audio thread
```

`AgateMeasure` (built with `MYZEL_BUILD_TOOLS`, in `build/plugins/agate/tools/`) prints every
gate's rows with their numbers:

```sh
build/plugins/agate/tools/AgateMeasure all                      # Gates 1-5, 7, 8 (a-d) and 9 on the tune half: the full grids
build/plugins/agate/tools/AgateMeasure flex                     # Gate 8 (a)-(d) and Gate 4's Speed jump
build/plugins/agate/tools/AgateMeasure flexperf --cpu 4         # Gate 8 (e), a Flex voice's cost; run it alone (void above load 2)
AGATE_CORPUS=.cache/agate/corpus build/plugins/agate/tools/AgateMeasure rootkey layers loudness crop onsets autoloop zonepernote
                                                                #   Gate 9 on the local corpus's tune half (tools/corpus fetches it);
                                                                #   --split holdout measures the holdout, once, at the end: each run is
                                                                #   logged in the corpus's holdout-runs.tsv and a second refused
                                                                #   (--holdout-again runs it anyway; that figure is not used);
                                                                #   --local-corpus DIR instead of $AGATE_CORPUS;
                                                                #   rootkey --exclusions FILE writes the NSynth exclusion list,
                                                                #   --listening DIR each excluded file beside a reference tone
build/plugins/agate/tools/AgateMeasure flex --dump DIR          # also writes every Gate 8 input and the listening renders to DIR
                                                                #   (autoloop --dump: every candidate's seam metrics; clicks --dump: each render)
build/plugins/agate/tools/AgateMeasure clicks --quick           # one gate on CI's grid
build/plugins/agate/tools/AgateMeasure stream                   # Gate 6, paced in real time (60 s nominal); run it alone
build/plugins/agate/tools/AgateMeasure browser                  # Gate 13: the facade listing 10,000 files, preview latency, previews beside a full pool
build/plugins/agate/tools/AgateMeasure perf --cpu 4             # Gate 12, cycles per voice (the measuring thread on a P-core; void above load 2);
                                                                #   64 voices streaming from .cache/agate/perf, unpinned
taskset -c 4 build/plugins/agate/tests/AgateTests_voice "[.perf]"  # the voice DSP's components alone (voice NOTES, Cost)
build/plugins/agate/tools/AgateMeasure selftest                 # the measurements on known answers
build/plugins/agate/tools/AgateMeasure --help                   # every gate and option (--rate, --jobs, --tsv, --dump, --update-golden ...)
```

An area's target compiles that area's sources (`src/dsp/<area>`, or `src/formats`) and those of
the areas it builds on (`tests/CMakeLists.txt`), without the processor; it appears once its test
folder has a source file (reconfigure after adding the first one). Every test executable runs with
`HOME` and `XDG_CACHE_HOME` in a temporary folder of its own on Linux (`tests/env/UserFolders.cpp`),
so no run reads or writes your settings, relink memory or caches.

`AgateUiSnapshot` renders the editor's scenes through the real processor, checks it (`--selftest`) and times it
([src/ui/DESIGN.md](src/ui/DESIGN.md), *Snapshot tool and self-test*):

```sh
xvfb-run -a -s "-screen 0 4000x2600x24" build/plugins/agate/tools/AgateUiSnapshot_artefacts/Release/AgateUiSnapshot <scratch dir> --selftest
xvfb-run -a -s "-screen 0 4000x2600x24" build/plugins/agate/tools/AgateUiSnapshot_artefacts/Release/AgateUiSnapshot <scratch dir> [--only <prefix>]
AGATE_TIMING_ONLY=1 taskset -c 4 xvfb-run -a -s "-screen 0 4000x2600x24" build/plugins/agate/tools/AgateUiSnapshot_artefacts/Release/AgateUiSnapshot <scratch dir>
AGATE_CHECKS_ONLY=review xvfb-run -a -s "-screen 0 4000x2600x24" build/plugins/agate/tools/AgateUiSnapshot_artefacts/Release/AgateUiSnapshot <scratch dir> --selftest
python3 tools/release.py screenshots agate --build build        # re-renders docs/screenshots (from the repository root)
```

The timing is judged at a load average of 2 or less (it prints the load with each figure). `AGATE_CHECKS_ONLY=<owner>`
runs one owner's self-test checks alone (`map`, `wave`, `mod`, `quick`, `sidebar`, `relink`, `manual`, `integration`,
`review`), the edit loop; the full `--selftest` is the gate. The nine screenshots in `docs/screenshots/` are the
scenes `map-01-default-dark` and `-light`, `quick-01-slice-dark`, `wave-01-loop-dark`, `mod-01-matrix-dark` and
`sidebar-05-browser-dark` (each saved as a named user instrument first so the header shows its name), and the
manual's `editor-04-advanced-light`, `map-06-drop-many-dark` and `manual-02-card-row-dark`; render into a scratch
folder and let `release.py` copy the ones that changed, never into the folder directly.

The factory content pack (`tools/content/README.md`: CC0 sources, the build, the checks, where it installs) is
built by `AgateContent` through Agate's own analysis, writers and processor:

```sh
cmake --build build --target AgateContent
python3 -I plugins/agate/tools/content/factory.py all --cache .cache/agate/content \
        --tool build/plugins/agate/tools/AgateContent --prune     # about 20 min, downloads one instrument at a time
build/plugins/agate/tests/AgateTests "[factory]"                  # the factory folder: the Browser's place, the pack read in place, unzipped presets
```

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option.
