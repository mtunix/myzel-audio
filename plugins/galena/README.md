# Galena Clipper

A clipper by **Myzel Audio** for making things louder. Pull the **Ceiling** down and Galena shaves
the peaks off at exactly that level; leave **Auto Gain** on and it turns the result back up by the
same amount, so the peaks stay where they were and the music gets denser.

![Galena](docs/screenshots/01-default-dark.png)

**Status: in development. M2: the editor.** The whole signal chain: the four modes with antialiasing per
factor, oversampling Off to 32× with Linear or Minimum phase filters, the safety clip at the Ceiling, Auto
Gain, Output, Delta and Bypass, at a constant latency per Filter (94 samples Linear, 7 Minimum, at 48 kHz),
every gate of PLAN.md measured by `GalenaMeasure`. The workbench editor (layout A, "Scope"): a scope showing
the input and, in the accent, what the clip removes, with the Ceiling as two lines you can drag; Clip and Out
meters; Live, Render and Filter in the toolbar with the latency; Dark and Light; free resizing. The plan, the
modes and every gate: [PLAN.md](PLAN.md); the DSP: [src/dsp/clip/NOTES.md](src/dsp/clip/NOTES.md); the
editor: [src/ui/DESIGN.md](src/ui/DESIGN.md).

Formats: VST3, CLAP, LV2, Standalone (Linux first; Windows/macOS build unsigned in CI).
Licence: AGPLv3. Third plugin of the tools lane after [Halite](../halite) and [Basalt](../basalt);
sibling of [Umber](../umber), [Cerulean](../cerulean), [Mulberry](../mulberry),
[Viridian](../viridian) and [Inkcap](../inkcap).

## Controls

Frozen from M0 (PLAN.md, *Controls* and *Parameter IDs*), in the host's order:

**Ceiling** (0 … −24 dB, default 0, 0.1 dB steps) · **Mode** (Hard, Soft, Smooth, Warm; default
Soft) · **Auto Gain** (on) · **Output** (±24 dB, 0.1 dB steps) · **Delta** (off) · **Bypass**.

**Oversampling** is state, not a parameter, so hosts cannot automate it: **Live** (Off, 2×, 4×, 8×,
16×, 32×; default 4×), **Render** (the same; default 16×) and **Filter** (Linear phase, Minimum
phase). It is saved with the session and in user presets. Delta and Bypass are in neither presets
nor the undo history.

Presets: user presets, A/B and undo; no factory presets, the list holds Default.

Buses: **Input** and **Output**, mono or stereo, the same on both; no side chain.

## Building

From the repository root (see [DEVELOPMENT.md](../../DEVELOPMENT.md)):

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS=galena
cmake --build build
```

Plugins land in `build/plugins/galena/Galena_artefacts/Release/` (VST3, LV2, CLAP, Standalone).

## Testing

```sh
ctest --test-dir build/plugins/galena --output-on-failure        # every Galena suite
build/plugins/galena/tests/GalenaTests                            # everything but [.perf]
build/plugins/galena/tests/GalenaTests "[parameters]"             # the frozen IDs, order, host names, ranges, steps, defaults, choices, read-outs
build/plugins/galena/tests/GalenaTests "[buses]"                  # mono -> mono, stereo -> stereo, no side chain
build/plugins/galena/tests/GalenaTests "[identity]"               # below the knee at Off the input delayed by the latency, bit for bit, every layout, rate, filter and block size 1 … 4096
build/plugins/galena/tests/GalenaTests "[clip]"                   # curves, antiderivatives, ADAA against exact references ("[adaa]"), pre-filters, the curve stage
build/plugins/galena/tests/GalenaTests "[engine]"                 # rate cap, stage widths, D(M), the latency table, pads, every engine's delay and passband
build/plugins/galena/tests/GalenaTests "[chain]"                  # the Ceiling (never past the one asked for), Auto Gain, Delta, switches, block sizes, bad input, mono
build/plugins/galena/tests/GalenaTests "[feed]"                   # the scope and meter columns, the ring, the epoch
build/plugins/galena/tests/GalenaTests "[state]"                  # session round trips, the oversampling state, the UI state, foreign, damaged and older state, restores off the message thread, saves on a host thread during edits
build/plugins/galena/tests/GalenaTests "[presets]"                # Default only; user presets and A/B carry the oversampling state, not Delta or Bypass
build/plugins/galena/tests/GalenaTests "[latency]"                # the reported latency at every rate, filter and factor, after a restore or a Filter change
build/plugins/galena/tests/GalenaTests "[realtime]"               # no allocation in processBlock while every parameter, factor, filter and mode moves
build/plugins/galena/tests/GalenaTests "[gates]"                  # every gate on its reduced grid ("[gates][aliasing]", "[gates][clicks]", ...)
build/plugins/galena/tests/GalenaTests "[golden]"                 # the committed excerpts against tests/golden, and bit-identity across block sizes
build/plugins/galena/tests/GalenaTests "[measure]"                # GalenaMeasure's self-test: every measurement on a known answer, ADAA against an exact reference
taskset -c 5 build/plugins/galena/tests/GalenaTests "[.perf]"     # % of one core per factor, filter, mode, Delta (note the load average)
xvfb-run -a tools/pluginval.sh galena build 10 vst3,lv2            # pluginval, strictness 10, VST3 and LV2
```

The editor: `GalenaUiSnapshot` renders its scenes through the real processor and checks it
(src/ui/DESIGN.md, *Snapshot tool and self-test*):

```sh
cmake --build build --target GalenaUiSnapshot
xvfb-run -a build/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <dir> --selftest   # the self-test
xvfb-run -a build/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <dir>              # the scenes as PNGs, then the timing
GALENA_TIMING_ONLY=1 xvfb-run -a build/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <dir>   # the timing alone
```

The scenes are deterministic (two runs give the same bytes) and end with a `scenes: PASS` line (the help-card
scenes must show their card); the timing covers the programme playing, no audio and silence playing.
`docs/screenshots` keeps a few of its scenes; the music in them is the tool's synthetic drums and bass.

Golden files are re-recorded only for an intended sound change, and the commit says so:
`GALENA_UPDATE_GOLDEN=1 build/plugins/galena/tests/GalenaTests "[golden]"` (or `GalenaMeasure
determinism --update-golden`).

## Measuring

`GalenaMeasure` renders through the processor, its controls set as a host sets them, and prints
each gate of PLAN.md (*Measurement and quality gates*) as a table with a PASS/FAIL line and the
worst figure; the methods and limits are in `src/dsp/clip/NOTES.md`. Exit status 0 when every gated
row passes, 1 when one fails, 2 on a usage error.

```sh
build/plugins/galena/tools/GalenaMeasure all --jobs 2             # every gate but perf, full grids (44.1, 48, 96 kHz; about 75 s)
build/plugins/galena/tools/GalenaMeasure all --quick --jobs 2     # the grids CI runs
build/plugins/galena/tools/GalenaMeasure aliasing --rate 44100 --filter linear --mode hard --factor 2
build/plugins/galena/tools/GalenaMeasure clicks --all-rows --tsv clicks.tsv
build/plugins/galena/tools/GalenaMeasure perf --cpu 5             # PLAN's budget; alone, a failing row above load average 2 is void
build/plugins/galena/tools/GalenaMeasure listen --out <dir>       # the listening kit
build/plugins/galena/tools/GalenaMeasure --help                   # gates and options
```

Gates: `ceiling`, `residue`, `aliasing`, `passband`, `autogain`, `delta`, `clicks`, `latency`,
`determinism`, `perf`, and `selftest`. **The listening kit** (`listen`) writes each committed excerpt,
normalised to a 0 dBFS peak, through every mode at Ceilings of −3, −6 and −12 dB and as Delta at
−6 dB (Render 16×, Linear, Auto Gain on), as 32-bit float WAV files with a `README.md` of their levels.

**Test material:** four excerpts of 5 s in `tests/corpus` (drums, bass, a vocal, a full mix), from
the AlbumDB multitracks under CC BY 4.0, the same files as Basalt's; provenance, licence and
checksums in `tests/corpus/excerpts.tsv` and `ATTRIBUTION.md`.

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option.
