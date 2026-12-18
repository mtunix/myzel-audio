# Galena Clipper

A clipper plugin by **Myzel Audio** for drums, buses and the master. Set **Input** so the loudest
peaks hit 0 dBFS (or press **Learn** and play the loudest part), then pull the **Ceiling** down and
Galena cuts the peaks off right there. Whatever mode or oversampling you pick, no sample gets past
the Ceiling.

I built it for a friend who was looking for a nice soft clipper.

![Galena](docs/screenshots/01-default-dark.png)

**[Download](https://github.com/mtunix/myzel-audio/releases/latest)** · **[Manual](docs/MANUAL.md)** ·
[How to install](../../README.md#installing) · [All Myzel Audio plugins](../../README.md)

Free and open source (AGPLv3). VST3, CLAP and Standalone on Linux, macOS and Windows, plus LV2 on
Linux and AU on macOS, from one installer per system that holds every Myzel Audio plugin. In beta
until 1.0: presets and saved sessions may change between releases.

What is in this version and what is not yet verified: [release notes](docs/RELEASE_NOTES.md).

## The modes

| Mode | Starts to bend | Sound |
|---|---|---|
| **Hard** | at the Ceiling | a plain hard clip: clean until it isn't, the most odd harmonics |
| **Soft** (default) | 6 dB under the Ceiling | the corner rounded over the top 6 dB |
| **Smooth** | 12 dB under the Ceiling | thickens early, the gentlest |
| **Warm** | Soft above, Smooth below | asymmetric: even harmonics too, both sides still at the Ceiling |

Each is a fixed curve that lands exactly on the Ceiling: no attack, no release, no filter inside the
clip. A safety clip at the session's rate takes off what the oversampling filters ring past it, so
the guarantee holds for sample peaks (not true peaks).

## Controls

**Input** (±24 dB before the clip, default 0) and **Learn** (sets Input so the loudest peak played
sits at 0 dBFS) · **Ceiling** (0 … −24 dB, default 0) · **Mode** (Hard, Soft, Smooth, Warm; default
Soft) · **Auto Gain** (on: exactly −Ceiling − Input dB of gain after the clip, so the output peaks
where the input did; off: Input is the drive) · **Output** (±24 dB, after Auto Gain) · **Delta**
(hear what the clip removes, at the output's gain) · **Bypass** (latency-aligned). Header: your
presets (no factory presets; the list holds Default), A/B, undo/redo, Bypass and ⚙ (theme, window
size, help). Every range and default: the manual's *Controls*.

**Oversampling** is a session setting, not a parameter: **Live** while you play (Off, 2×, 4×, 8×, 16×,
32×; default 4×), **Render** when the host renders offline (default 16×), capped at 1.6 MHz, and
**Filter**: **Linear phase** (94 samples at 44.1/48 kHz, 93 at 88.2/96, 91 at 176.4/192) or **Minimum
phase** (7 samples at every rate). The latency depends on the Filter only. It is saved with the session
and in your presets.

The editor is one resizable view (from 760 × 420, no fixed aspect) in a dark and a light theme: a
scrolling scope with what the clip removes in colour and the Ceiling as two lines you drag, Clip and
Out meters, and the oversampling with the latency in the toolbar (`src/ui/DESIGN.md`).

Buses: **Input** and **Output**, mono or stereo, the same on both; no side chain.

## For developers

How it's built, building, testing and measuring. Setup for the whole repository:
[DEVELOPMENT.md](../../DEVELOPMENT.md). The DSP, its measurements and every gate:
[src/dsp/clip/NOTES.md](src/dsp/clip/NOTES.md) and the meters' feed
[src/dsp/feed/NOTES.md](src/dsp/feed/NOTES.md); the editor: [src/ui/DESIGN.md](src/ui/DESIGN.md).

### How it's built

- **Memoryless curves at the oversampled rate,** antialiased per factor: Off the bare curve (so idle is
  bit-identical), 2× first-order ADAA after an 8-tap pre-filter, 4× and up second-order ADAA after a
  5-tap pre-filter. ADAA averages the curve, so it stays within the Ceiling.
- **Half-band oversampling with hand-specified stages** (Linear: Galena's own equiripple FIRs, −116 dB;
  Minimum: JUCE's IIR, −110 dB), one engine per factor and filter, all built in `prepareToPlay`; a
  factor or Live/Render change warms the new engine up unheard and crossfades over 20 ms; every engine
  padded to the slowest one's delay.
- **The safety clip** after the down-sampler (and Warm's 5 Hz DC blocker) holds the Ceiling; it costs
  aliasing where the filters overshoot, gated before it and reported after it.
- **Gated against the task** (`GalenaMeasure`, 44.1, 48 and 96 kHz, both filters, every factor and
  mode): zero samples over the Ceiling; the safety clip's residue under its bound; aliasing per mode
  and factor before the safety clip; passband ±0.01 dB and Off bit-identical; Auto Gain exactly
  −Ceiling − Input dB; Output + Delta = the linear part within −100 dB; clicks under −60 dB; latency as
  reported; goldens. The ceiling, autogain, delta and clicks gates run Input over its range too.
- **CPU budget**, at 48 kHz stereo, one core, Linear, Warm, Delta off: 1.3 % at 4×, 3.7 % at 16×
  (1.5 / 4.0 % with the Ceiling automated); measured 1.07–1.17 % and 2.93–3.21 %. The editor's budget
  is 5 % of a core at 200 %; measured 1.53–1.66 %.

### Status

Version 0.2.0 ([release notes](docs/RELEASE_NOTES.md)). Verified on Linux: every test suite (159 cases),
every gate of `GalenaMeasure` on its full grids, the editor's self-test, pluginval at strictness 10 on
the VST3 and the LV2, clap-validator 0.4.1 on the CLAP (no failures; one warning, the release notes'
*Known issues*), the Standalone starting and running under a virtual display, the release tarball and
its `install.sh`. Not yet verified: a DAW, a listening pass on real material, Windows and macOS by
hand, the editor's CPU on a real desktop, a screen reader. Known issues: the manual's *Limits and
known issues*.

### Building

From the repository root (`../..`); dependencies: [DEVELOPMENT.md](../../DEVELOPMENT.md).
`-DMYZEL_PLUGINS=galena` builds only Galena:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS=galena
cmake --build build
```

Plugins land in `build/plugins/galena/Galena_artefacts/Release/{VST3,CLAP,LV2,Standalone}`.
`tools/package.sh galena build` builds a release tarball in `dist/` with an `install.sh`.

### Testing

```sh
ctest --test-dir build/plugins/galena --output-on-failure        # every Galena suite
build/plugins/galena/tests/GalenaTests                            # everything but [.perf]
build/plugins/galena/tests/GalenaTests "[parameters]"             # the frozen IDs, order, host names, ranges, steps, defaults, choices, read-outs, Learn's Input, Auto Gain's amount
build/plugins/galena/tests/GalenaTests "[processor]"              # the processor through the host API: metadata, buses, idle, Output, Bypass, block sizes, latency, state, no allocation
build/plugins/galena/tests/GalenaTests "[buses]"                  # mono -> mono, stereo -> stereo, no side chain
build/plugins/galena/tests/GalenaTests "[identity]"               # below the knee at Off the input delayed by the latency, bit for bit, every layout, rate, filter and block size 1 … 4096
build/plugins/galena/tests/GalenaTests "[clip]"                   # curves, antiderivatives, ADAA against exact references ("[adaa]"), pre-filters, the curve stage
build/plugins/galena/tests/GalenaTests "[engine]"                 # rate cap, stage widths, D(M), the latency table, pads, every engine's delay and passband
build/plugins/galena/tests/GalenaTests "[chain]"                  # the Ceiling (never past the one asked for), Auto Gain, Delta, switches, block sizes, bad input, mono
build/plugins/galena/tests/GalenaTests "[input]"                  # Input: Auto Gain −Ceiling − Input dB, a clipped bus at its own peak, Input as the Ceiling over g, under automation, Delta, the feed's scale
build/plugins/galena/tests/GalenaTests "[learn]"                  # Learn's peak: the raw input, the louder channel, reset, silence, NaN and inf
build/plugins/galena/tests/GalenaTests "[feed]"                   # the scope and meter columns, the ring, the epoch
build/plugins/galena/tests/GalenaTests "[state]"                  # session round trips, the oversampling state, the UI state, foreign, damaged and older state, restores off the message thread, saves on a host thread during edits
build/plugins/galena/tests/GalenaTests "[presets]"                # Default only; user presets and A/B carry the oversampling state, not Delta or Bypass
build/plugins/galena/tests/GalenaTests "[latency]"                # the reported latency at every rate, filter and factor, after a restore or a Filter change
build/plugins/galena/tests/GalenaTests "[realtime]"               # no allocation in processBlock while every parameter, factor, filter and mode moves
build/plugins/galena/tests/GalenaTests "[gates]"                  # every gate on its reduced grid ("[gates][aliasing]", "[gates][clicks]", ...)
build/plugins/galena/tests/GalenaTests "[golden]"                 # the committed excerpts against tests/golden, and bit-identity across block sizes
build/plugins/galena/tests/GalenaTests "[measure]"                # GalenaMeasure's self-test: every measurement on a known answer, ADAA against an exact reference
build/plugins/galena/tests/GalenaTests "[gatekit]"                # the shared gate kit on known answers: rows, the measure tool, the click metric, the golden check
build/plugins/galena/tests/GalenaTests "[manual]"                 # the embedded manual: every heading's anchor against GitHub's, a section and a table row by anchor, the map's links
build/plugins/galena/tests/GalenaTests "[manualkit]"              # the shared manual reader (common/manual) on known answers: anchors, sections, rows, the map file, the link
build/plugins/galena/tests/GalenaTests "[manualcard]"             # the help card's markdown (common/manual/Blocks.h): spans, lists, tables, the full manual's lines, rows, malformed input
build/plugins/galena/tests/GalenaTests "[manualview]"             # the section view (common/ui): every section of the seven manuals in both kits' looks, scrolling, the highlight, the link line, accessibility
taskset -c 5 build/plugins/galena/tests/GalenaTests "[.perf]"     # % of one core per factor, filter, mode, Delta (note the load average)
xvfb-run -a tools/pluginval.sh galena build 10 vst3,lv2            # pluginval, strictness 10, VST3 and LV2
xvfb-run -a clap-validator validate build/plugins/galena/Galena_artefacts/Release/CLAP/Galena.clap   # clap-validator 0.4.1 (a release binary from free-audio/clap-validator)
```

Run anything that loads the plugin (pluginval, clap-validator, the Standalone) with a scratch `HOME`
when a Myzel Audio installation is present: an installed copy in `~/.lv2` shadows the build.

The editor: `GalenaUiSnapshot` renders its scenes through the real processor and checks it
(`src/ui/DESIGN.md`, *Snapshot tool and self-test*):

```sh
cmake --build build --target GalenaUiSnapshot
xvfb-run -a build/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <dir> --selftest   # the self-test
xvfb-run -a build/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <dir>              # the scenes as PNGs, then the timing
GALENA_TIMING_ONLY=1 xvfb-run -a build/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <dir>   # the timing alone
```

The scenes are deterministic (two runs give the same bytes) and end with a `scenes: PASS` line (the help-card
scenes must show their card); the timing covers the programme playing, no audio and silence playing.
`docs/screenshots` keeps only the scenes the docs and the website show (`tools/release.py screenshots galena`
re-renders them); the music in them is the tool's synthetic drums and bass.

Golden files are re-recorded only for an intended sound change, and the commit says so:
`GALENA_UPDATE_GOLDEN=1 build/plugins/galena/tests/GalenaTests "[golden]"` (or `GalenaMeasure
determinism --update-golden`). A missing golden file, or one of another length, fails.

### Measuring

`GalenaMeasure` renders through the processor, its controls set as a host sets them, and prints
each gate as a table with a PASS/FAIL line and the worst figure; the methods and limits are in
`src/dsp/clip/NOTES.md` (*Gates*, *Measured in M1*). Exit status 0 when every gated
row passes, 1 when one fails, 2 on a usage error.

```sh
build/plugins/galena/tools/GalenaMeasure all --jobs 2             # every gate but perf, full grids (44.1, 48, 96 kHz; about 2 min)
build/plugins/galena/tools/GalenaMeasure all --quick --jobs 2     # the grids CI runs
build/plugins/galena/tools/GalenaMeasure aliasing --rate 44100 --filter linear --mode hard --factor 2
build/plugins/galena/tools/GalenaMeasure clicks --all-rows --tsv clicks.tsv
build/plugins/galena/tools/GalenaMeasure perf --cpu 5             # the CPU budget; alone, a failing row above load average 2 is void
build/plugins/galena/tools/GalenaMeasure listen --out <dir>       # the listening kit
build/plugins/galena/tools/GalenaMeasure finalstages --jobs 2 --out <dir>   # #52's final-stage study, CSVs (about 8 min)
build/plugins/galena/tools/GalenaMeasure finalstages-listen --out <dir>      # #48's candidates as WAV, for listening (about 740 MB)
build/plugins/galena/tools/GalenaMeasure --help                   # gates and options
```

Gates: `ceiling`, `residue`, `aliasing`, `passband`, `autogain`, `delta`, `clicks`, `latency`,
`determinism`, `perf`, and `selftest`. **The listening kit** (`listen`) writes each committed excerpt,
normalised to a 0 dBFS peak, through every mode at Ceilings of −3, −6 and −12 dB and as Delta at
−6 dB (Render 16×, Linear, Auto Gain on), as 32-bit float WAV files with a `README.md` of their levels.
**The final-stage study** (`finalstages`) measures candidates for the stage after the down-sampler and
writes its CSVs to `--out`, not committed (NOTES, *Final stages against the safety clip*). **Its
candidates for listening** (`finalstages-listen`, #55) write today's safety clip, the margins and the
true-peak limiter on the excerpts, pink noise, a sweep and high tones, as rendered and RMS-matched, with a
`README.md` of their levels and true peaks: 44.1 and 48 kHz, both filters, Hard and Warm, 16× by default.

**Test material:** four excerpts of 5 s in `tests/corpus` (drums, bass, a vocal, a full mix), from
the AlbumDB multitracks under CC BY 4.0, the same files as Basalt's; provenance, licence and
checksums in `tests/corpus/excerpts.tsv` and `ATTRIBUTION.md`.

### References

- J. D. Parker, V. Zavalishin, E. Le Bivic, *Reducing the Aliasing of Nonlinear Waveshaping Using
  Continuous-Time Convolution*, DAFx-16, 2016: first-order ADAA.
- S. Bilbao, F. Esqueda, J. D. Parker, V. Välimäki, *Antiderivative Antialiasing for Memoryless
  Nonlinearities*, IEEE Signal Processing Letters 24 (7), 2017: second-order ADAA.
- elphnt's CLIP (a Max for Live device): the inspiration for a Ceiling with peak-matched Auto Gain and
  an activity scope. The names, look, curves and DSP are Galena's own.
- The open-source clippers in the survey of `src/dsp/clip/NOTES.md` (OpenClip Multiband, IronClip,
  PeakEater, LSP Clipper, Airwindows ClipOnly2 and ADClip8) were read on their pages; no code was
  taken from them.

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option.
The editor's typefaces, Inter and JetBrains Mono, are under the SIL Open Font License 1.1
(`common/ui/workbench/assets/fonts/OFL.txt` at the repository root, the workbench kit's; versions,
sources and checksums in `ATTRIBUTION.md` beside it). The committed test excerpts are CC BY 4.0 cuts
of AlbumDB's multitracks (`tests/corpus/ATTRIBUTION.md`); nothing from them is shipped in a plugin.
