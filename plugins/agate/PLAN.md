# Agate: Project Plan (research draft)

Beside this plan, read on demand: `DECISIONS.md` (the decision log, *Settled N*), `REFERENCES.md`
(sources). Each section moved there keeps a stub heading here.

> Plugin: **Agate** (`Agte`; chosen 2026-12-02, web-screened, registers unchecked, *Open* 1) · Vendor: **Myzel Audio** · Third
> plugin of the **third lane** (the tools), after [Halite](../halite) and [Basalt](../basalt); the
> lane's first instrument. Beside the family ([Umber](../umber), [Cerulean](../cerulean),
> [Mulberry](../mulberry), [Viridian](../viridian), [Ochre](../ochre)) and the second lane
> ([Inkcap](../inkcap))

An open-source sampler. Drop one sound and play it, slice it or loop it; drop a folder and Agate
maps it across the keys, finds each file's pitch, stacks the velocity layers by loudness and loops
what sustains. Everything you map stays visible and editable in one window: the key map, the zone
list and the waveform, on the lane's workbench, freely resizable.

The capability target is the *category* of modern DAW samplers: Apple Logic Pro's Sampler and
Quick Sampler (the user's reference, 2026-12-02), Ableton's Sampler and Simpler, Bitwig's Sampler.
The DSP, names, look, presets and content are our own. Product names never appear in the product,
presets or marketing; they appear here and in the NOTES as references.

**Status (2026-12-19):** **M0 to M5 done; 0.1.0 prepared for Myzel Audio 0.5.0, not yet published** (*Milestones*; the full
entries in `HISTORY.md`; the hand-over to the user in `HANDOFF.md`, local). Agate is a sampler with its
workbench editor (`src/ui/DESIGN.md`), a manual (`docs/MANUAL.md`, mapped to every control by
`src/ui/ManualMap.tsv`, F1 grows a control's help into its section), 0.1.0 release notes
(`docs/RELEASE_NOTES.md`) and a factory pack of 17 CC0 instruments built by `tools/content/` (a separate
download, not published). The engine plays through the processor (MIDI, MPE and CLAP note expressions in,
nine stereo outputs, 22 parameters frozen), with streaming, the player's four tiers and the seam buffer, the
voice DSP, the matrix, Flex on Bungee, the analysis jobs, Quick's four modes, every format of M3 and the
Browser; M5 added the relink dialog, the Browser's preview waveform, the save and A/B notes with an *Embed
samples in the session* item (Settled 93, 94). Validated on Linux: ctest, the editor's self-test, pluginval
at strictness 10 (VST3, LV2), clap-validator 0.4.1 (CLAP: no failure, one warning from the wrapper), the
Standalone for 10 s, the Linux tarball installed and validated from the user folders, and the audio thread
with the editor open: 0 allocations, 0 locks.

**Open gates, with their figures** (every timed one at a load average of 2 or less, `powersave` governor,
core 4; the machine is a desktop, Settled 101):
- **Gate 8:** four rows held by name: 8d Rhythmic +7 / +12 st 1.42 / 1.18 ms against 1 ms; 8c `egmd-117`
  26.55 ms against 10 ms at 1.25×, 11 of 12 onsets at 1.5×. **8e:** sixteen Rhythmic voices' note-on
  3.84 ms against 1.5 ms (Settled 91); Tonal off its root 1.098 % at +1 st against 1.059, 2.06 % at r 2
  against 2, 4.10 % at r 4 against 4, 2.21 % for a 96 kHz file against 2 (Settled 90); every Rhythmic
  row and every root row passes.
- **Gate 9** (holdout, measured once): VSCO root 94.1 % (the organ), NSynth electronic exact note 85.6 %
  against 88 %, exact note outside the exclusion list 93.2 % against 98 %, zone per note on VSCO.
- **Gate 10:** ConvertWithMoss never run (hand-written expectations instead); FluidSynth's four held rows.
- **Gate 11:** relocation on Windows and macOS and the embedded size in real hosts not measured.
- **Gate 6:** RealtimeSanitizer not run (no Clang ≥ 20 here); the allocation and lock counters pass.
- **Gate 12, marginal** (#5 stays open): the M5 verify's four valid runs (load 1.04–1.50) pass r 0.5, r 2,
  r 4 and 64 voices every time (96.2–96.9 / 185.8–188.1 / 270.3–272.6 cycles against 97.9 / 195.8 / 342.6,
  6.20–6.25 % against 6.4 %); r 1.02 passes three (96.88, 97.06, 97.41) and fails one (99.47 against 97.9):
  under 1 % of headroom there. **Passing since M5:** Gate 13 ((a) 17.19–17.23 ms against 20) and Gate 10's
  SFZ cost (85,804 regions/s against 20,000 at load 1.21, the first valid figure).

**What only a human can do** (the user's; nothing here was faked):
- **Listen:** nobody has heard a render. The folders under `.cache/agate/listening/` each hold a README of
  what to listen for: `content/` (the 17 factory demos: the piano choice, the organ's upper half and the
  voice's octave, Clarinet's layers, the tuning outliers), and the earlier passes (`flex/`, `analysis/` and
  `analysis-time/` with the NSynth exclusion list, `browser/`, `m2-demo/`).
- **Hosts:** Ardour, Bitwig, Reaper, Carla and Zrythm with VST3, CLAP and LV2, the Standalone with a real
  audio and MIDI device, a Browser row dragged onto the Map in a host.
- **CI on Windows and macOS**: Windows built and ran on 2026-12-22 (five tests red, fixed or held in
  Settled 103); macOS first built and ran on 2026-12-23 (a build stop and three tests red, Settled 104,
  105); auval on the editor; the paced rows on GitHub's runners.
- **Legal** (root `LEGAL.md`, *Agate*): the name's registers (*Open* 1), the Bungee MPL-2.0 notice in binary
  releases (*Open* 3), the Caveman Cosmonaut readme's older licence line beside its CC0 LICENSE.
- **The first release** (`docs/RELEASING.md` §3): merge `main` (0.4.0) into the branch, run the six siblings'
  `[presets]` and `[state]` suites after the shared preset change, `installer/plugins.tsv`, the CHANGELOG,
  the root README, `site/`, the issue templates, the social preview, `DEVELOPMENT.md`; tag and publish; the
  factory pack as a release asset (`.cache/agate/content/out/`).

The user settled the shape, the name, Flex in v1 and a file browser (*Settled* 1–5); the manager and the
milestone agents settled the rest (*Settled* 6–105, `DECISIONS.md`; 66–84 the editor's, 85–102 M5's,
provisional). What is left in *Decisions* without a Settled number is a recommendation **to confirm**.
Three research passes fed the first draft (*References*): Logic's Sampler in detail, the Linux and
open-source landscape with the formats, and sampler engine engineering.

## Why this sampler, on Linux, now

The survey (2026-12-02, *References*) found no maintained, open sampler on Linux that maps inside
the plugin with a modern interface:

- **sfizz** (BSD-2), the reference open SFZ player, was **archived on 2026-06-21**. Its UI is a file
  loader and a few knobs; there is no mapping editor, no global envelope over a library, no multi-out.
- **Shortcircuit XT** (Surge Synth Team; MIT core, AGPL-3.0 binaries) is the closest open
  competitor: deep (parts, groups, zones, processors, mod matrix, CLAP note expressions), in public
  beta since January 2026 with nightlies only, its README still warning that much is incomplete;
  time-stretch is deferred past 1.0. Dense, studio-console interface.
- **Decent Sampler** is free but closed, its instruments authored in XML outside the DAW; Linux
  users report crashes.
- **TX16Wx** has a beta Linux build (free, Pro tier paid, closed); users call it the best native
  sampler; host problems (blank VST3 GUI in Waveform, Reaper crashes).
- **TAL-Sampler** is paid, closed, loved for its vintage converters; **samplv1** (GPL-2+) plays one
  sample; **LSP Multi-Sampler** is complete but lab-like; **liquidsfz** and **LinuxSampler** are
  players (LinuxSampler's licence forbids commercial reuse of its code); **Sitala** 2.0 dropped Linux.

What Linux users say is missing (KVR, linuxmusicians, Ardour forum; Reddit was not reachable):
mapping inside the DAW, drum pads with multi-out, a global envelope and performance controls on top
of a library, stability in Linux hosts, a polished interface, open sample content, and slicing with
time-stretch.

**Agate's gap** is that combination: Logic-style mapping and analysis in a workbench interface,
stable in Ardour, Bitwig, Reaper, Carla and Zrythm, VST3, CLAP, LV2 and Standalone, Linux first.
It is not the first open multisampler (Shortcircuit XT, LSP), and the release text never says so.

## What makes Logic's Sampler good (what we take)

From the inventory (*References*, Apple's Logic Pro User Guide 13.0):

1. **One window.** Synth, Mod Matrix, Modulators, Mapping and Zone panes in one scrolling window;
   panes hide, solo (Option-click) and maximise. Reviews praise "big, clear controls" and mapping and
   editing in one place.
2. **Analysis on drop.** "Optimized" drop targets detect pitch, set the root, build velocity layers
   by loudness, auto-loop, balance gain and crop silence. The root key comes from the file header,
   the file name (60, 060, C3) or analysis, in a chosen order.
3. **Bulk remapping.** Remap to notes, white or black keys, roots, evenly, to round robin; pivot
   stacks into spreads; mirror velocities; fill gaps; normalise to −12 LUFS.
4. **Groups that switch on rules.** "Enable by" key switch, CC range, articulation ID, MIDI channel,
   bend, tempo, combinable; round robin, release triggers, exclusive (choke) classes, voice limits,
   key and velocity crossfades with a curve choice.
5. **A mod matrix with Via.** 20 slots, Source → Target × Amount scaled by a Via range; right-click
   any knob to *Add Modulation*; sample start, loop position and sample select are targets.
6. **Flex per zone:** a sample keeps its speed at every pitch, or follows the tempo.
7. **Quick Sampler**, the one-file sibling: Classic, One Shot, Slice (transient, beat, equal,
   manual) and Recorder modes; it upgrades into Sampler.

What users miss in it, and Agate should not: zones don't light as they play; Zone per Note
detection is hit and miss; Quick Sampler's 4 mod slots; no SFZ export or portability; two plugins
where one would do.

## The lane, applied

The tools lane (`../halite/PLAN.md`, *The third lane: tools*) was written for effects. For an
instrument:

| Lane rule | For Agate |
|---|---|
| **Name** is a mineral or rock | **Agate**: banded chalcedony, cut into slices that show its layers. Velocity layers and slices are the sampler's two shapes (*Open* 1) |
| **Measured against the task** | Interpolation aliasing and passband, clicks at every voice event, loop seams, streaming under a stalled disk, determinism across block sizes, and the analysis's accuracy on labelled material: root key, onsets, loop quality (*Gates*) |
| **Transparent when idle** | **The identity gate:** a zone at its root key, filters off, amp envelope at full sustain and no modulation plays its file **bit-exactly** at the file's own rate. Colour (filter drive, vintage converters) is always a choice |
| **Few main controls, the rest one click away; direct manipulation** | The display is the instrument: drag zones on the key map, markers on the waveform, curves on the envelopes. The control bar shows only the selected scope's main controls |
| **The workbench, one view, free resizing** | The Navy canvas and kit (moved to `common/` by Agate or Basalt's M4a, whichever comes first, Settled 8), the lane palette (Settled 33), free resizing. One view with tabs inside the display, as Halite's Timeline and Cloud |

## Decisions (Settled where marked, the rest recommended, to confirm)

| Topic | Decision |
|---|---|
| Licence | **AGPLv3**, as the siblings. MIT and BSD code (Shortcircuit XT's core, sfizz, Signalsmith Stretch, r8brain) may be reused with attribution in `NOTICE`; Bungee (MPL-2.0) is linked unmodified with its licence text |
| Framework | **JUCE 9**, C++20, CMake + CPM, Catch2, `myzel_add_plugin(… INSTRUMENT)` (*Shared infrastructure*) |
| Platforms | **Linux first.** Windows and macOS from CI, unsigned |
| Formats | VST3, CLAP, LV2, Standalone (MIDI device input, audio input for the recorder). AU later with macOS |
| Shape | **One plugin, two depths** (Settled 2) (*Two depths*): a **Quick** page for one sound (Classic, One Shot, Slice, Record) and the **full instrument** (groups and zones). Quick is a view of a one-group instrument, so it grows into the full one without a conversion |
| Engine | Groups of zones, rule-based group selection, per-voice sample player, two filters, envelopes, LFOs, a mod matrix (*Engine*) |
| Interpolation | **Four tiers, measured in M0** (Settled 9): Draft linear, Standard, High and Render a 16-tap sinc on a 2× source up to a ratio rx and a ratio-scaled sinc above; Render whenever the host renders offline (*Interpolation*) |
| Memory | **Streaming designed in from M1:** a preloaded head per sample, loops resident, a process-wide loader pool filling pooled rings; "load into RAM" is the same path with whole files (*Streaming*) |
| Analysis | Pitch (root key and fine tune), loudness, auto-loop, silence crop, transient slicing, file-name parsing: **offline, on a worker thread, never on the audio thread** (*Analysis*) |
| Native format | `.agate`, a versioned JSON instrument that references its samples; `.agatepack`, a zip (stored) bundle with the samples inside (*Formats*; the spelling: `src/formats/NOTES.md`) |
| Import | **v1:** SFZ (v1 plus the common v2 and ARIA opcodes), SF2/SF3, Bitwig `.multisample`, Decent Sampler `.dspreset`. **1.1:** Logic `.exs`, best effort (*Open* 3) |
| Export | SFZ and `.multisample`, so nothing made in Agate is locked in |
| Audio files | WAV, AIFF, FLAC, Ogg Vorbis (JUCE's readers); WAV `smpl`/`inst` and AIFF `MARK`/`INST` for root and loops; `acid` for tempo |
| Time-stretch | **Flex in v1** (Settled 4): per zone and per slice, **Bungee** (MPL-2.0), chosen by the M0 measurement (Settled 10), with two Flex types, Rhythmic and Tonal; Signalsmith Stretch (MIT) the fallback (*Flex*) |
| MIDI and expression | Notes with velocity and release velocity, sustain and sostenuto, bend, mod wheel, CCs, channel and poly aftertouch, **MPE** in every format, CLAP note expressions and per-note macro modulation (*Expression*) |
| Outputs | Stereo Main plus **8 stereo auxiliary outputs** (Out 2 … Out 9, drums to the mixer), assignable per group and zone |
| Effects | **None in v1.** The siblings are the effects; per-group level, pan, filters and drive cover the instrument |
| Content | A small factory library from openly licensed recordings, downloaded separately, not in the installer (*Content*) |
| Browser | **A file browser in v1** (Settled 5): places, search, preview, load, and *Send to* the drop targets without dragging (*Browser*) |
| UI | The workbench, **direction A (tabs)** (Settled 6), the lane palette (Settled 33): Map, Wave and Mod views in one display, a sidebar with Groups or the Browser, an on-screen keyboard (*UI*) |

## Two depths

**Quick** (the default for a new instance with one sound): drop a file and choose how it plays.

| Mode | What it does |
|---|---|
| **Classic** | Chromatic from its root, held while the key is held; loop with crossfade, forward, reverse or alternate |
| **One Shot** | Plays start to end whatever the key does; fades; forward or reverse |
| **Slice** | Cuts at transients (sensitivity), beats, equal divisions or by hand; one slice per key from a start key (chromatic, white or black keys); gate or play to end; slice fades; Flex keeps each slice at the host tempo; drag a slice's MIDI pattern out to the host where it accepts drops |
| **Record** | Records the plugin's audio input, starting now or on a threshold, straight into Classic |

Quick shows the waveform large, Pitch, Filter and Amp with their envelopes, and two LFOs. Under the
hood it is a one-group instrument, so *More* opens the full instrument on the same sound with
nothing converted, and a one-group instrument opens in Quick.

**Full instrument:** any number of groups and zones, the key map, the zone list, every rule and the
whole mod matrix. Drop a folder or a multisample format.

**Built in M2** (`src/dsp/build/NOTES.md`, `src/plugin/OPERATIONS.md`), without an editor yet: the
four modes as data on one group (Classic and One Shot share the zone; Slice and the plain zone stash
each other in the Quick settings, saved with the document); slicing by transients, beats, equal
divisions or by hand, re-slicing that keeps each slice's edits; Record from the audio input, now or
on a threshold, into Classic; Drag MIDI's pattern; *More* is the identity on the data. Every action
is an asynchronous operation with one undo step or none, and a document that loads wins over any
operation begun before it (Settled 34).

## Engine

Instrument → groups → zones. A zone is one audio file region; a group holds zones and the rules that
decide whether they play.

- **Zone:** root key and fine tune, key and velocity range, level, pan, key-scaled level, pitch
  tracking (an amount, 0–200 %), reverse, one-shot; sample start and end, fade in and out, an
  anchor (the frame that lands on the beat under Follow tempo); loop on, mode (forward, reverse,
  alternate), start and end, crossfade length and shape (equal gain, equal power, or *correlated*
  from Auto-loop), *play to end on release*; a round-robin position and a random range; offsets as
  a group's; output.
- **Group:** level, pan, output, mute and solo; key and velocity crossfades (linear dB, linear gain,
  equal power) and a crossfade source (velocity, a CC or a macro, continuous, so the mod wheel can
  morph dynamic layers); **selection rules**, combinable: key switch (a key range; last, down, up or
  previous), up to four CC ranges, articulation, MIDI channel, bend range, tempo range, round robin
  (chains of groups and positions within a group; cycle, or random without an immediate repeat),
  release trigger (with decay), legato only, first note only; voice limit; **note polyphony** per
  key with SFZ's velocity self-mask; a **directional choke** (a class and the classes that stop it,
  with a fade or the release); offsets for the envelopes, the filters and drive, additive.
- **Voice:** the sample player (*Interpolation*), two filters in series or parallel with a blend,
  one drive stage before both (`tanh (d·x)/tanh d` at 2× with first-order ADAA), amp envelope, two
  more envelopes, four LFOs (poly or mono, synced, delay, fade, phase); an amplitude velocity curve
  per instrument (presets or breakpoints).
- **Filters:** low-pass, band-pass, high-pass, notch and peak in 12 and 24 dB, TPT state-variable
  (`common/dsp/Filters`) plus one character ladder (an LP 24); per-filter key tracking about a key
  centre. Gate: each type matches its bilinear (prewarped) design within 0.01 dB to 0.45·fs, and
  its analogue prototype within 0.1 dB in the passband for f ≤ 0.4 × Nyquist and cutoffs up to
  4 kHz (the ladder 3 kHz: 0.101 dB at 4 kHz and 48 kHz, measured in M1); the stopband's warping is reported (the first wording, the prototype within 0.1 dB to
  0.4 × Nyquist at every cutoff, is out of a bilinear filter's reach: measured in M0).
- **Envelopes:** DAHDSR with a curve per attack, decay and release segment (exact laws in
  `src/dsp/engine/NOTES.md`, *Envelopes*) and velocity sensitivity; ENV 1 drives the amplitude, and
  its attack, decay, sustain and release are the host parameters. ENV 1's decay and release are
  floored at 2 ms by the engine, with a two-pole output smoother (two one-poles of 0.5 ms: one alone
  failed the click gate for a release at a sine's peak, M1).
- **Mod matrix:** 24 slots (Logic 20, Quick 4: a fixed number, no "add" limit to explain).
  Source (with a curve) → Target × Amount, scaled by a Via; invert on Source and Via; per-slot
  bypass and scope (every voice, or one group's); amounts in the target's unit; three default
  slots; right-click any control for *Add modulation*. Sources: velocity, release velocity, key,
  random per note, envelopes, LFOs, bend, mod wheel, channel aftertouch, note pressure (poly
  aftertouch, MPE and CLAP pressure), note slide, CLAP expression and vibrato, CCs, macros 1–8, a
  constant. Targets: pitch, sample select, sample start (reach capped at 20 s), loop position
  (±1 loop length) and length (×0.5…×2), filter cutoff and resonance, drive, blend, level, volume
  (dB), pan, LFO rate and depth, envelope stages, glide, Flex speed. Units, limits and rates:
  `src/dsp/engine/NOTES.md`, *Mod matrix*.
- **Voices:** a polyphony cap (default 64, up to 256; instrument data, not a host parameter), mono,
  legato (single trigger) and glide. The pool holds cap + 32 voices so fades never take a playing
  voice; one note-on starts at most cap voices. Legato hands a line to a zone of another group when
  the voice's own group selects none on the new key, so a split or a key switch never silences it. Stealing takes released voices first, the quietest; then held voices older than 50 ms, the
  quietest; then the oldest; the stolen voice fades over 6 ms, raised-cosine (sfizz's fast-off
  time, *References*). Note-on, release, steal and choke never click (*Gates*).
- **Events** are sample-accurate: the block is split at every event; coefficients update on an
  absolute 16-sample grid, gains smooth per sample.
- **Macros:** 8, host-automatable, assignable in the matrix; the only automatable parameters
  besides the global ones, because zones and groups come and go (*Parameters*).
- **Instrument data** (fields, units, defaults, IDs) is specified once in
  `src/dsp/engine/NOTES.md`; `src/formats/NOTES.md` spells it as `.agate` JSON.

### Interpolation

Playback ratio is one number, `r = 2^(semitones/12) · fileRate / hostRate`, so pitch and sample-rate
conversion are one pass. Chosen in M0 by measurement (Settled 9; `src/dsp/player/NOTES.md`):

| Tier | r ≤ rx | r > rx | Use |
|---|---|---|---|
| **Draft** | linear on the 2× source | the same (folds on pitch-up) | many voices on a weak machine |
| **Standard** (default) | 16-tap Kaiser sinc on the 2× source | ratio-scaled Kaiser sinc on the file's samples: 16 taps at a 48 kHz host, 32 at 44.1, 8 at 96 | playing |
| **High** | the same | 48 / 96 / 16 taps | mixing |
| **Render** | the same | 64 / 96 / 24 taps | whenever the host renders offline |

- **The 2× source** is made at load for every tier by the linear-phase half-band in
  `common/dsp/Oversampler2x.h`, whose copied phase is the file itself, so Gate 1 holds bit-exactly
  at every tier; it is stored as two planes in file frames (memory × 2, *Streaming*).
- **rx** = max (1, (1 − b/hostRate)/0.5465), b the top of the audio band: 1.067 (+1.1 st) at 48 kHz,
  1.0 at 44.1 kHz, 1.45 at 96 kHz. Up to rx the 2× path is alias-free; above it the scaled kernel's
  cutoff follows the ratio (J. O. Smith), its stretch capped at 8 (+3 octaves). A voice crossing rx
  crossfades the two paths linearly over one tick, with one semitone of hysteresis (measured in M1:
  never worse than a hard switch, up to 12 dB better at 44.1 kHz; a ±50-cent vibrato about rx
  switches once a second instead of 12 times). Running the 2× path above rx for band-limited files
  is rejected: none of the 18 corpus excerpts is under −120 dB above 0.4535 · fileRate.
- **Measured** (host 48 kHz, files 44.1/48/96 kHz): worst spur −131.8 dB at r ≤ rx (the float32
  floor) for every tier but Draft; above rx Standard −46.8 dB, High −127.3, Render −135.8; passband
  Standard ±0.034 dB, High and Render −0.00001 dB; Draft −23 dB spurs and −2.4 dB droop.
- **Rejected:** the optimal polynomials on 2× (not interpolating, so no exact identity; droop that
  needs pre-emphasis; slower than the 16-tap sinc), a fixed-cutoff sinc as the top tier (sfizz's:
  folds on pitch-up), a scaled sinc on the raw file at r ≤ 1 (−20 to −46 dB at −12 st).
- **Padding:** every resident region and ring carries P = 400 real frames on each side, both
  planes, enough for the longest kernel at the stretch cap; loops wrap in position space (the
  kernel reads the file's own frames; forward and reverse loops crossfade by a dual read, alternate
  loops reflect). Loop points latch for a pass; a moved loop is taken at the seam
  (`src/dsp/player/NOTES.md`, *The pass*).

### Streaming

`src/dsp/stream/NOTES.md`.

- Each sample keeps a **preloaded head** (default 32 k frames, a user setting in Advanced) covering
  the start and the reach of sample-start modulation (capped at 20 s, scaled by the slots that can
  reach the zone); reverse zones keep the tail. **Loops** (and the run-out after *play to end*) are
  always resident, widened when loop position or length is modulated, so only the run-up to a loop
  streams.
- A voice starts from the head at once; a **process-wide loader pool** (one dispatcher polling every
  1 ms, 2–4 workers, one worker per file at a time) fills rings from a **pool of cap + 32 + 4**
  taken only by streaming voices: 528 KiB per stereo ring up to 48 kHz files (both planes),
  84.6 MiB for the pool at cap 128. The 4 spare rings and the audio thread taking back a stopped
  ring no job writes guarantee every voice a ring, a whole chord replaced in one block included
  (Settled 27). The pool is shared by the snapshots while the cap and the ring length stay, so an
  edit allocates no rings (Settled 26). There is no request queue: the audio thread writes each
  ring's stream under a generation count and sets its state, and the dispatcher scans the rings.
  Old buffers are freed off the audio thread through the engine's release queue. Two workers hold
  about 128 voices at 2 ± 2 ms a read, four about 256: `clamp (hardware / 4, 2, 4)` stays.
- The sample store is process-wide, shared by instances while any lives; thread-safe, so an offline
  render settles a fresh instrument itself before its first block (Settled 28).
- **Underrun:** the voice fades out over 2 ms and a counter shows in the status line; the audio
  thread never waits in real time. While the host renders offline, a voice waits for its data.
- Memory-mapped reading is not used: a page fault on the audio thread is a blocking read.
- "Load into RAM" is a user setting (`UserSettings`, never the session) with a per-instrument limit
  (default 1 GiB, both planes); under it whole files load through the same path.
- Later, not v1: `mlock` of rings and heads, after measuring whether swapping ever reaches them.

### Flex

A zone or a slice with **Flex** on keeps its original speed at every pitch (pitch and time
decoupled), or with **Follow tempo** plays at the host tempo; **Speed** multiplies or divides the rate
(½×, 1×, 2×) and is a mod target. Tempo comes from the file's `acid` chunk, the slice grid, or
*Derive from loop length* (the user says how many bars).

- **Library:** **Bungee** (MPL-2.0, grains; handles reverse and zero speed) at `61f52bf`
  (v2.4.39), chosen by the M0 measurement (Settled 10; `src/dsp/flex/NOTES.md`); Signalsmith
  Stretch (MIT) the fallback; Rubber Band (GPL-2+) the listening reference only. Bungee is built as
  a static target from M1, with its MPL-2.0 text in `LICENSES.txt` and a NOTICE paragraph.
- **Two Flex types**, a selector beside Follow tempo and Speed: **Rhythmic** (the default for every
  zone, a 5.3 ms hop: slices, drums, speech, anything with attacks) and **Tonal** (opt-in, a longer
  hop: sustained notes and chords).
- **Per voice, real time:** Bungee stretches time only, and the player's interpolator does the
  pitch, so every tier applies to Flex voices too (the 2× plane is made from Bungee's output in real
  time). The stretcher's latency is hidden by a pre-roll computed at the note-on, not reported to
  the host and not read early, so the zone's anchor is only the beat point. Speed modulation is
  clamped to ±2 octaves, never 0. Flex voices have their own cap (default 16) and steal among
  themselves first.
- **Measured** (48 kHz, stereo, r = 1): a Flex voice costs 0.85–0.93 % of a core; Rhythmic keeps
  drum onsets within 5 ms at 0.75–1.5× (≥ 91.7 % of strong onsets on the committed E-GMD excerpts,
  worst 5.8 ms) and starts within 1 ms of a plain voice; transparency at Speed 1 (TLSD) 0.61 dB
  Rhythmic, 0.09 dB Tonal. No render has been auditioned yet.
- **Built in M2** (`src/dsp/flex/NOTES.md`, *As built in M2*): the Flex voice in the engine with
  the FIFO's 2× plane, a pool per config (the cap and 4 slots: 11.0 MB Rhythmic, 31.4 MB Tonal at
  48 kHz stereo), Speed and Follow tempo through the matrix (no host tempo: the zone's own tempo,
  Settled 44), the Flex cap, and the polyphony cap taking a Flex voice first only within a rank
  (Settled 41). Gate 8 through the engine: transparency and synthetic onsets pass; held and shown
  failing: Rhythmic starts at +7 and +12 st (1.42 and 1.18 ms against 1 ms) and `egmd-117` at 1.25×
  (one strong onset 26.6 ms off) and 1.5× (one missed). Cost, void (load average 3.7): 0.90 %
  Rhythmic, 1.08–1.11 % Tonal at r = 1.
- **Offline option:** *Render Flex* writes the stretched audio as a new file next to the instrument
  for zones that never change tempo, and the zone plays it as plain audio. As built, the file is the
  stretched zone and the stretcher's tail; the zone records the first part's length
  (`renderedLength`) and its loop and fades scale by it (Settled 40).
- **Off is untouched:** a zone with Flex off never passes through the stretcher (the identity gate
  holds).

### Expression

`src/plugin/NOTES.md`, *What each format delivers*; `src/dsp/engine/NOTES.md`, *Expression*.

- **CLAP** (clap-juce-extensions `6bde108`): note expressions, note IDs, chokes, note-end events,
  per-note modulation of the macros and voice info, through the wrapper's capability interface
  (M1); out of the box the wrapper drops them, so the processor opts in. Tuning, volume and pan
  expressions apply to the voice directly; pressure, brightness, expression and vibrato are matrix
  sources. Built in M1: per-note macro modulation applies at the sub-block's start (the wrapper
  passes no time) and one without a note ID reaches every note; a note-on of velocity 0 plays at
  1/127; note-offs and chokes take wildcards; every note, a key switch's included, gets its
  `NOTE_END`.
- **MPE** carries expression in every format (LV2, VST3 through JUCE's CC emulation, CLAP's MIDI
  dialect, the Standalone), decoded by Agate (JUCE's `MPEInstrument` locks and allocates). MPE
  settings (lower, upper or both zones; bend range, default 48 semitones) are instrument data; an
  incoming MPE configuration message (RPN 6) overrides them for the session (Settled 16). MPE
  pressure and poly aftertouch share *Note pressure*. Bend range up to ±96 semitones.
- CC 7 and 11 act on the output buses and CC 10 on each voice's pan, by default.
- VST3 note expressions are dropped by JUCE and stay out of scope.

## Analysis

All offline on a worker thread, results written into the zone, every result editable, the original
file never changed (Crop writes a new file next to the instrument, as Logic does).

| Job | Method | Gate (*Gates*) |
|---|---|---|
| **Root key and fine tune** | a pYIN-like tracker (Agate's constants, set on data) over the stable part, the median of the voiced frames, with an octave check; MPM (McLeod & Wyvill 2005) as the fallback; file-name parsing (note names, MIDI numbers) and header data first when present, in a user-set order | VSCO: correct note on ≥ 98 % of confident results, confident on ≥ 90 %; NSynth: pitch class ≥ 98 % per source on every label, exact-note floors per source (85 / 88 / 76 %), an exclusion list decided by ear in M2 (Settled 21); fine tune within 5 cents on synthetic tones |
| **Velocity layers** | integrated loudness (BS.1770, attack-weighted window) sorts files dropped on one key; even or loudness-proportional ranges | layer order matches the labelled order (VSCO's low and high layers: NSynth notes are peak-normalised) |
| **Auto-loop** | normalised cross-correlation near the end of the stable part, candidates ranked by seam error with longer loops preferred, the *correlated* crossfade (Fink, Holters & Zölzer 2016, eq. 17); "next candidate" on repeat | rank 0 passes the seam metrics (step and spectral jump within the loop body's own spread) on ≥ 80 % of sustained notes, a pass among the first three on ≥ 90 % |
| **Crop and fades** | silence threshold relative to the file's peak, 1 ms fades | no clicks at the new ends |
| **Slicing** | SuperFlux onsets (Böck & Widmer 2013) with a sensitivity, beat and equal divisions, manual markers | F-measure ≥ 0.9 at ±50 ms on the E-GMD holdout, after a lag audit |
| **Zone per note** | split one long file at onsets, then root key per slice | as root key and slicing |
| **Normalise** | per zone to a loudness target (default −12 LUFS integrated, as Logic); *Optimized* keeps a velocity stack's balance (one gain per stack) | within 0.1 LU |

Labelled material, openly licensed only (the lane's rule; Settled 22): NSynth (CC BY 4.0) for root
key and loops, VSCO 2 Community Edition (CC0) for root key, layer order and loops, E-GMD 1.0.0
(CC BY 4.0) for slicing; a tune half and a holdout half of each, and 18 committed short excerpts
for CI (`tests/corpus/`, attribution in its `ATTRIBUTION.md`), as Halite's two tiers. Measured on
the tune half (`src/dsp/analysis/NOTES.md`): VSCO root 94 of 94 confident, NSynth pitch class
98.3 / 100 / 99.2 % and exact note 87.4 / 90.6 / 78.6 % of confident results (acoustic,
electronic, synthetic), slicing F 0.925, auto-loop rank 0 passing on 85.2 % of VSCO's sustained
notes (94.3 % among the first three). The analysis cache is keyed by the formats fingerprint plus
an analysis version.

**Built and measured in M2** (`src/dsp/analysis/NOTES.md`, *M2 results*): every job above in C++
on a job service with a cache, run on drops and on existing zones. The holdout half, measured once
(2026-12-18; `AgateMeasure` now logs each holdout run and refuses a second, Settled 47): **pass**
slicing F 0.938, auto-loop VSCO rank 0 88.3 % and a pass among the first three 100 %, layer order
41 of 41 pairs, crop 0.289 / 0.353 of the body, NSynth pitch class 99.1 / 99.7 / 99.6 %, zone per
note on NSynth (F 0.938, pitch class 98.6 %), Normalise on NSynth in the run after the M2 fix (the
first run gave 1.22 LU against 0.1, one gain step on a decaying note; Normalise has no tuned
constant, so the fix cannot fit the holdout, and the second run counts: Settled 49); **fail** VSCO
root 94.1 % of confident (all six OrganLoud notes an octave under their SFZ root: a design
question, an organ's root is the key the organist expects), NSynth electronic exact note 85.6 %
against 88 % (organ_electronic_007 −12 on 78 notes), exact note outside the exclusion list 93.2 %
against 98 % (the list is chosen by a periodicity rule until someone listens), zone per note on
VSCO (F 0.887, root 94.5 %). File names: a number next to a tempo, take or copy word is never a root, and a lone number
needs a numbered set or a confident analysis (Settled 37).

## Formats

`src/formats/NOTES.md` (the spelling; the semantics are `src/dsp/engine/NOTES.md`'s).

- **Native:** `.agate`, a versioned JSON document (`version` and `minReaderVersion`): the
  instrument, its groups, zones and matrix, the host parameters' values as `globals`, the Quick
  mode, the UI state that belongs to the instrument (selected view, zoom), and each sample as **a
  relative path, an absolute path and a fingerprint**: size plus XXH64 over the first and the last
  64 KiB, as 16 hex digits (Settled 17). `.agatepack` is a stored zip with the `.agate` and its
  samples, for sharing, read in place, not unpacked; v1 refuses packs above 4 GiB − 1 or 65,535
  entries (no Zip64 in JUCE's reader or writer).
- **Host session state** (Settled 15): the scaffold's `AgateState` tree (the parameters, the UI
  state) whose `Instrument` child holds the `.agate` text and its path; never the audio, unless the
  user turns on *Embed samples in the session* (an instrument setting, off by default), which turns
  the state into a stored zip of that tree and the samples. No wrapper tells project saves from
  preset saves (clap-juce-extensions has no `state-context`), so the setting applies to every save
  and the manual says so.
- **Missing samples:** a relink dialog that searches chosen folders by name and fingerprint, fixes
  every zone at once and remembers the folder (built in M5, Settled 93; `src/ui/DESIGN.md`, *Relink*).
  The instrument loads with the missing zones silent and marked, never refuses to load.
- **LV2:** JUCE 9.0.5's LV2 wrapper passes no state features and has no Worker, so `state:mapPath` is
  out of reach; the fingerprint relink covers LV2 session moves and the manual says so (Settled 18).
  Ardour sessions losing sfizz's paths after a rename stays a case for the M5 host runs.
- **Import:**

| Format | Status | Scope |
|---|---|---|
| SFZ | open spec (sfzformat.com) | v1 opcodes plus the v2 and ARIA ones free libraries use; unknown opcodes listed in a load report, never silently dropped |
| SF2 / SF3 | published RIFF spec; SF3 adds Ogg Vorbis | one preset per instrument, its preset zones as groups, generators mapped to the engine; the browser lists a bank's presets |
| Bitwig `.multisample` | open spec, MIT, with an XSD | complete; also exported |
| Decent Sampler `.dspreset`, `.dslibrary` | documented XML | mapping, groups, envelopes, round robin; its custom UI not |
| Logic `.exs` | undocumented binary, partially reverse-engineered (ConvertWithMoss, jpcima's notes) | 1.1, best effort (*Open* 3) |
| Kontakt `.nki` | closed, encrypted for commercial libraries | **never** |

ConvertWithMoss (LGPL-3.0) is the test oracle for the importers: its outputs are committed as
expectations, so CI needs no Java; FluidSynth renders are a second oracle for SF2.

**Built and measured in M3** (`src/formats/NOTES.md`, each format's *As built*): every importer in
the table above but `.exs`, through one entry point that tells the format by name and reads on a
worker; SFZ and `.multisample` export (an SFZ export decodes SF2 and zip samples to WAV, Settled
58; no exporter ships a sample whose file changed, Settled 59); `.agatepack` on Agate's own zip
layer (stored, read in place; a deflated entry extracted once to the user cache, held to 2 GiB;
names Windows cannot hold and zip bombs refused, Settled 52–54); relink as described; the session
with embedded samples (a save that leaves a sample out reports it, Settled 56; A/B slots are not
embedded, Settled 57). ConvertWithMoss could not run here (the session's policy refused to
execute it), so its oracle is replaced by hand-written expectations, the feature files and
FluidSynth (*Gates* 10).

## Browser

Drag and drop is the fast way in; the browser is the reliable one, and the way libraries are opened.
On Linux, dragging between applications is uneven (Ardour's GTK drag), and SFZ, SoundFont and Decent
Sampler libraries live in folders. Logic 13 added a unified browser for the same reason: select loops
or one-shots there and make an instrument from them.

- **Where:** the sidebar's second mode, **Groups | Browser**. In Browser the sidebar widens from 280
  to 360 px so the map stays in view beside it.
- **Places:** favourite folders (added by the user; `UserSettings`, never the session), the factory
  pack, recent files and instruments. **Search** over the places by name, type and root key.
- **Everything Agate opens, side by side, tagged by type:** WAV, AIFF, FLAC, OGG; `.agate`,
  `.agatepack`; SFZ, SF2/SF3, DS (`.dspreset`, `.dslibrary`), MULTI (`.multisample`). Files the
  current instrument uses carry a dot.
- **Preview:** a click plays the file on a **preview voice** outside the polyphony, at its own level
  (default −12 dB) through Main; optionally at the host tempo (through Flex, when the file has a
  tempo) or at the key last played. *Auto-preview* plays each file as it is selected. A host stop
  stops it. An instrument previews by playing its middle-C zone.
- **Load:** Enter or a double-click opens an instrument (asking first if the current one is
  modified), or adds an audio file to the selected group at its detected root. **Multi-select and
  *Send to*** one of the drop targets (Chromatic, Optimized, Velocity stack, Slice, Zone per note),
  with the same analysis as a drop. Dragging from the browser onto the map works as from the file
  manager.
- **Info line:** length, rate, bit depth, channels; root key and tempo from the file header, the file
  name or the cached analysis, saying which.
- **Off the audio thread:** listing, header reads and analysis run on background threads, the
  results kept in a small on-disk cache keyed by the sample fingerprint (*Formats*: the same one as
  relink) and the analysis version. The preview voice sits outside the pool with a ring of its own.
  The back end and Gate 13's measurements: `src/formats/NOTES.md`, *Browser back end*.
- **Built in M3:** the back end behind M4's sidebar, `Browser` (`src/plugin/Browser.h`): places and
  settings in the user's settings file, shared by every open instance (Settled 61), listing and
  search on their own thread, info lines for the rows on screen within 1 MiB a file, the analysis
  disk cache (one folder per analysis version, Settled 64), the preview voice (a stop during a
  looping zone's release ends within 2 ms), Load and *Send to*. Not yet: the sidebar itself (M4).
- **Not in v1:** tags, ratings and collections; online libraries.

## Content

The ecosystem argument cuts both ways: Agate plays SFZ, SF2, Decent Sampler and Bitwig libraries
from day one. For a first sound out of the box, a small factory library is built **only from
openly licensed recordings**, each licence checked before any file enters the repository or the
pack. The pack is a separate download (`.agatepack`), not part of the installer. Checked in M0
(`src/formats/NOTES.md`, *Content*):

| Candidate | Licence | Attribution |
|---|---|---|
| **VCSL**, Versilian Community Sample Library (orchestral, percussion; a superset of VSCO 2 CE) | CC0 1.0 | not required |
| **Osiris Piano** (Versilian Studios and Karoryfer Samples) | CC0 1.0 | not required |
| **Salamander Grand Piano V3** (Alexander Holm) | CC BY 3.0 Unported | required: the credit line and the licence URI in the pack |
| VSCO 2 Community Edition | CC0 1.0; its readme asks for credit and no resale on its own | requested, not required |

Recommendation: CC0 material first (VCSL for orchestral and percussion; Osiris or Salamander for the
piano, chosen by listening in M5).

**Built in M5** (Settled 96, 97; `tools/content/README.md`): 17 instruments, CC0 only (VCSL, VSCO 2 CE for
the strings, winds and brass VCSL lacks, Osiris Piano, Karoryfer's legato vocal tutorial and Caveman
Cosmonaut, Virtuosity Drums), one stored `.agatepack` built reproducibly by `factory.py` and `AgateContent`
through Agate's own analysis, writers and processor; `AgateContent check` opens each instrument from the
pack and passes all 17 (the figures in `HISTORY.md`, M5). Open: the listening pass (`.cache/agate/
listening/content/README.md`: the piano choice, the organ's upper half and the voice's octave, the tuning
outliers, Clarinet's layers), publishing the pack, and whether the instruments menu should list a pack's
instruments without unzipping (`PresetManager::scanDocuments`, shared code).

## Parameters

**22, frozen at M0** (Settled 12; the table with ranges, defaults and mappings:
`src/plugin/NOTES.md`, *Parameters*, pinned by `tests/ParameterTests.cpp`): Volume, Pan, Tune,
Glide, Poly Mode, the 8 macros, filter 1 and 2 cutoff and resonance, amp attack, decay, sustain and
release, Quality. The parameters are the instrument's own values (the *Instrument* scope of *Edit
at*); groups and zones add offsets. Zone and group settings are instrument data (saved in the
`.agate`), not host parameters: their number changes with every instrument. Macro assignments are
how a zone setting is automated. No polyphony-cap and no bypass parameter; Quality is saved with the
session but not in instruments or A/B.

## UI: the workbench

Logic's one window, laid out as a workbench. **The display is the instrument.** **Direction A**
(tabs inside one display) (Settled 6), drawn 2026-12-02 in `docs/mocks/` (below), in the lane palette
(Settled 33; the mocks' lavender is not used). **Built in M4** (2026-12-19) as the table says; the authority on
what was built is `src/ui/DESIGN.md` (tokens, layout, every view, the editor model, the rules, UI state keys,
rendering and its measured cost, the snapshot tool). Where it differs from the plan below:

- **Edit at** is the control bar's scope (Instrument · Group · Zone) and the toolbar's breadcrumb, not a toolbar
  menu; every control edits the instrument's parameter at Instrument scope and its offsets at Group and Zone.
- **Groups are named by number chips** on the Map (Settled 74); a playing zone lights as a wash with an edge
  (Settled 75); a missing sample is hatched and named, never coral (Settled 76).
- **Mod's panel** (envelopes, LFOs) is instrument-wide; the offsets per group and zone stay the control bar's.
- **One history** for parameters and instrument edits (Settled 73); *Add modulation* on every control's
  right-click (Settled 66, 70).
- **Built in M5** (what M4 left): the Browser's preview waveform, the relink dialog (Settled 93), the A/B note
  and the save report's warning as kit dialogs with an *Embed samples in the session* item (Settled 94). Not
  built: export, pack writing and Render Flex controls, a Load into RAM control (Settled 98), an embedded-size
  warning (Settled 99).

| Area | Contents |
|---|---|
| **Header** | as Halite and Basalt: wordmark, preset (instrument) field, A/B, undo, redo, voice and memory read-out (`23 / 64 · 412 MB`), ⚙. No Bypass: an instrument's bypass is the host's |
| **Display toolbar** | **Quick · Map · Wave · Mod** tabs, the scope (Instrument, a group, a zone), zoom, snap, the sidebar toggle |
| **Map** | key map: the keyboard across, velocity up; zones as rectangles in their group's tint, the root key marked, **zones light while they play** (Logic's missing feature); drag edges, move, stack, spread; drop files anywhere, with drop targets (Chromatic, Optimized, Velocity stack, Slice, Zone per note) shown while dragging |
| **Wave** | the selected zone's waveform in the two Navy tones, markers for start, end, fades, loop and its crossfade, anchor; snap to zero crossings; the play position of every voice on this zone; Auto-loop and its candidates |
| **Mod** | the matrix as rows, with a small curve per source; envelopes and LFOs drawn and draggable |
| **Quick** | the one-sound page (*Two depths*): the waveform large, mode, slice markers, Pitch, Filter, Amp |
| **Sidebar** (collapsible) | **Groups:** groups and zones as a sortable list (Logic's Group and Zone views); multi-select edits are relative; a group's rules. **Browser** (*Browser*): places, search, the file list, preview and Send to |
| **Keyboard strip** | on-screen keys under the display: played notes, key switches in their own colour, the instrument's range |
| **Control bar** | the selected scope's main controls: Pitch, Filter (type, cutoff, resonance, drive), Amp envelope, Glide, Macros |
| **Advanced row** | polyphony, voice mode, quality tier, preload size, outputs, MPE |
| **Status line** | help for the control under the pointer; on the right: quality tier, streaming underruns, missing samples |

- **Mocks (2026-12-02), in `docs/mocks/`** (index and tokens: `docs/mocks/README.md`; sources and a
  renderer in `docs/mocks/source/`).
  Build M4 against these boards:

  | Board | PNG | Shows |
  |---|---|---|
  | **A · Tabs, Map** | `01-a-map.png` | Direction A: key map, selected zone and handles, zones lit while playing, keyboard strip, Groups sidebar (groups, rules, zone list) |
  | **B · One window** | `02-b-one-window.png` | Direction B, not chosen (kept for the record): group and zone tree, the map over the zone's waveform, folding panes |
  | **A · Wave** | `03-a-wave.png` | Markers, voice playheads, loop seam, Auto-loop candidates, zone inspector |
  | **A · Quick, Slice** | `04-a-quick-slice.png` | Quick's modes, 16 transient slices with their keys, Flex with Follow tempo and Speed, Drag MIDI, Open as instrument |
  | **A · Mod** | `05-a-mod.png` | The matrix with Via and bypass; Envelope 2's editor |
  | **A · Drop** | `06-a-drop.png` | The five drop targets over the map, root-key order, layering |
  | **A · Browser** | `07-a-browser.png` | The sidebar in Browser mode (*Browser*): places, search, files, preview, Send to |
  | **A · Map, Light** | `08-a-map-light.png` | Board 01 in the Light theme |

  Shared parts on every board: header (no Bypass; voices and memory read-out), toolbar, control bar
  with an *Edit at* Instrument · Group · Zone scope, status line, keyboard strip. Direction B (a
  tree beside stacked panes, Logic's way) and the other accents (blue lace, carnelian) were not
  chosen.
- **Colours: the lane palette** (Settled 33, superseding 6's lavender; common/DESIGN.md, *Workbench*,
  *Lane palette*): what acts (the selection, markers, handles, focus) in the lane's amber; groups' and
  zones' tints from the categorical set "Stepped", in its order, each with its name or number; the
  caution coral reserved. The mocks' `ACC` and `GT` are not used.
- **Free resizing, reflow, window sizes, themes, settings:** the kit's rules (Halite's
  `src/ui/DESIGN.md`).
- **File drops** from the file manager and from hosts that drag audio (Bitwig, Reaper; Ardour's GTK
  drag is a known gap to test, and the browser's *Send to* is the way round it).

## Shared infrastructure

- **`myzel_add_plugin(… INSTRUMENT)`** in `cmake/MyzelPlugin.cmake`, **added by Agate in M0**
  (Settled 7): `IS_SYNTH` and `NEEDS_MIDI_INPUT`, so VST3 lists Instrument first, LV2 makes the
  class `InstrumentPlugin` and AU registers as `aumu` (CI's auval picks the type from the flag).
  Extra output buses are the processor's. Ochre uses it.
- **The workbench kit in `common/ui/workbench/`:** **Agate moves it** before its M4 (Settled 8),
  reading every plugin's docs and running every plugin's self-test; if Basalt's M4a has moved it by
  then, Agate uses it. The text parsers and read-outs Agate and Basalt share go to `common/plugin/`
  in the same move.
- **`common/plugin/`:** presets, A/B, undo, session. Agate's presets are instruments (`.agate`), so
  the preset manager gains a file-backed kind beside the parameter-only one, backward-compatible
  for every sibling; specified in `src/plugin/NOTES.md`, (i). **Built in M3** (`common/DESIGN.md`,
  *Presets, A/B, session*): `PresetFormat::document`, read on the manager's thread, applied as one
  undo step, *Modified* by a document revision against a baseline in the UI state, A/B with
  documents; a host whose rebuild runs answers `presetDocumentBusy()`, and a load's undo or redo
  then refuses whole (Settled 50). `AgateTests_presetkit` checks the siblings' presets and sessions
  against a golden text recorded before the change.
- **`common/dsp/`:** `Filters` (TPT SVF), `Blocks` (smoothers), `Oversampler2x` (the 2× source).
  New, starting in Agate: the sample player, the streaming loader, the analysis jobs. They move to
  `common/` if Ochre or a later instrument needs them.
- **Code layout** (Settled 11): `src/dsp/player` (interpolation, loops), `src/dsp/stream` (sample
  store, loader, rings), `src/dsp/engine` (instrument data, voices, filters, envelopes, matrix),
  `src/dsp/flex` (Bungee voices), `src/dsp/analysis` (offline jobs), `src/formats` (`.agate`,
  import, export, packs, relink, browser back end), `src/plugin` (processor, parameters, state),
  `src/ui` from M4; a `NOTES.md` per area, one test executable per DSP area as the siblings'.

## Performance budget

At 48 kHz, one core, gated in cycles on the reference machine (i9-12900K) and reported on CI:

- **The player alone**, stereo (`src/dsp/player/NOTES.md`, *Performance budget*): Standard ≤ 60
  cycles per sample (0.06 %) at r ≤ rx, ≤ 160 at r = 2, ≤ 280 at r = 4; High ≤ 400 and ≤ 750; Draft
  ≤ 40 everywhere; the copy path ≤ 30. **Measured in M1** (48 kHz): Standard 22.6 / 23.0 / 111.0 /
  194.2 at r = 0.5 / 1 / 2 / 4, the copy 5.3: inside the budget. At a 44.1 kHz host, not
  budgeted, Standard measures 202.5 at r = 2 and 371.1 at r = 4.
- **A Standard voice** with two filters and three envelopes, ENV 2 and ENV 3 each moving a cutoff,
  measured through the engine (Gate 12): **≤ 0.1 %** of a core at r ≤ rx (64 voices ≤ 6.4 %),
  ≤ 0.2 % at r = 2, ≤ 0.35 % at r = 4. **Not met in M1:** 111–113 cycles at r 0.5 and 1.02
  (≤ 97.9), 199 at r = 2 (≤ 195.8), 285 at r = 4 (passes); 64 voices 6.9 %; the verify run at load 1.56, valid under the rule below, confirmed it: 109.1 /
  110.7 / 198.1 / 283.4 cycles, 6.96 %. The voice DSP alone went
  from 79 to 48 cycles in M1 (fused SIMD filters, a tick that skips unchanged inputs, bit-exact;
  64 with ENV 2 and 3 routed to the cutoffs), and the engine spends about 24 cycles per voice
  besides. The budget stays: the next steps are the
  engine's per-voice overhead and the voice's tick (`src/dsp/engine/voice/NOTES.md`, *Cost*).
  **M2** (#5, sound-identical, the voice battery bit-exact after each step; `src/dsp/engine/NOTES.md`,
  *Measured in M2*): 106.8 → 97.9 at r 0.5, 111.2 → 99.0 at r 1.02, 196.9 → 185.2 at r 2, 281.7 →
  268.2 at r 4, 64 voices 6.94 → 6.30 %, the engine with no voice 41.3 → 25.6. Every M2 figure was
  taken at a load average of 3.5–6.7 and is void. **The first valid run** (2026-12-19, load 1.84,
  the M3 code): **fails by 0.6–1.7 %**: 98.5 cycles at r 0.5 and 99.6 at r 1.02 against 97.9, 64
  voices 6.41 % against 6.4 %; r 2 185.5 and r 4 270.5 pass; 64 voices from disk 0 underruns, the
  loader 13.0 % of a core, worst time to empty 0.247 s. **M5 passes** (`powersave` governor, load
  1.31–1.95, the player's `sum2` and an exact `toPos`, sound-identical): 96.7 / 97.1 / 187.1 / 271.8
  cycles, 64 voices 6.20 %, 0 underruns from disk (the loader 44 % of a core at 0.95 GHz). The M5 verify's four
  valid runs (load 1.04–1.50): r 0.5, 2, 4 and 64 voices pass every time; r 1.02 passes three (96.88, 97.06,
  97.41) and fails one (99.47): **marginal**, under 1 % of headroom; #5 stays open.
- **The load rule:** every cycle figure is taken with the measuring thread pinned to a P-core of the
  reference and the 1-minute load average at or below 2; above, the run is void (Settled 23).
- **A Flex voice:** ≤ 1 % at r = 1 and Speed 0.5–1, ≤ 1.2 % at Speed 2, scaling with r (≤ 4 % at
  r = 4); 16 Flex voices' note-on ≤ 1.5 ms; measured locally under `[.perf]` with the load average
  recorded (void above 2). **M5** (load 1.44–1.57): the root rows, now on the player's copy path without
  the half-band (Settled 89), pass (Rhythmic 0.69 %, Tonal 0.92 %); off the root the budget scales as
  max (1, r) % with the half-band (Settled 90): Rhythmic passes every row, Tonal fails at +1 st (1.098 %
  against 1.059), r 2 (2.06 %), r 4 (4.10 %) and a 96 kHz file (2.21 % against 2); the note-on 3.84 ms
  fails (Settled 91).
- **Streaming:** zero underruns at a 32 k-frame head with 64 voices from an SSD; the loader's CPU
  and the worst time to empty reported. **Measured in M1:** 0 underruns, the loader 28–35 % of a
  core, worst time to empty 0.247 s (60 s, the page cache dropped); the verify run read 62–68 % with
  a warm page cache. **M2** (#7): the figure is CPU seconds and depends on the core type (28.5 % on
  P-cores, 47.1 % on E-cores, the same instructions); the loader's half-band then went from 30 to
  12 % of a core (`src/dsp/stream/NOTES.md`, *The loader's CPU figure*); 0 underruns at 64, 128
  and 256 voices.
- **The editor** ≤ 5 % (Halite's budget). No host thread pool reaches the plugin (the CLAP wrapper
  has no `thread-pool`): the budget stays one core.

## Gates

Each gate's exact signals, measures and thresholds live in the NOTES of the areas it checks (each
has a *Gates* table); this list is the summary.

1. **Identity:** a zone at its root key, filters off, drive 0, amp at full sustain, no modulation,
   file rate = host rate: output bit-exact to the file, at every tier, resident and streaming, with
   FTZ and DAZ on (a neutral stage skips its multiply). M0: the processor's share passes (silence is
   +0.0 on every channel); the player prototype is bit-exact. M1: passes through the engine and the
   processor (1 242 rows).
2. **Aliasing** per tier: steady sines at −24 … +36 st, files at 44.1, 48, 96 kHz, every host rate,
   and r = 1.02 and 1.09 just above rx: worst spur ≤ −125 dB at r ≤ rx (every tier but Draft);
   above rx High ≤ −120 dB and Render ≤ −125 dB to the cap r = 8, Standard ≤ −40 / −48 / −68 dB at
   48 / 44.1 / 96 kHz hosts; the sweep reported.
3. **Passband** to 20 kHz at 0 and −12 st: Draft ≥ −3 dB, Standard ±0.05 dB, High and Render
   ±0.001 dB.
4. **Clicks:** note-on at a non-zero start, release, steal, choke, mono re-trigger, round-robin
   change, group crossfade, Flex Speed jumps: third-difference crest on a 220 Hz sine sample
   ≤ −60 dB (the family's metric), at 44.1, 48, 96 kHz and blocks 1, 64, 512; fades are
   raised-cosine (a 6 ms linear fade measures −46.9 dB); underrun, mute and edit rows reported. Each
   row also checks that the expected kill happened and that the new voice sounds on its bus.
5. **Loop seams:** periodic material at r = 0.5…7.9: forward X = 0 bit-exact, crossfaded ≤ −130 dB,
   alternate ≤ −115 dB; real loops (the committed VSCO sustained excerpts through the engine, with
   and without crossfade, under modulation of pitch, loop position and loop length) pass the
   analysis seam metrics (step and jump ≤ 1, with the loop's own crossfade ≤ max (1, 1.01× the same
   loop baked), Settled 46); with X = 0 the step stays within 1.5× the same loop baked into a file
   and played at the same ratio and tier (Settled 24). M2: the seam buffer plays every X = 0 row at
   1.000× the baked step. Under modulation the bound is the very passes taken, baked
   (Settled 111): all 295 rows pass.
6. **Streaming:** a fault-injecting reader: 64 voices for 60 s with 0 underruns at nominal settings;
   a 3 s stall gives each affected voice one clean fade (crest ≤ −60 dB) and one count, the others
   none; a failing file fades and the instrument plays on; a chord of streaming voices at the cap
   replaced within one block underruns nowhere; RealtimeSanitizer (`AGATE_RTSAN`) where Clang ≥ 20 is
   present, the allocation counter always.
7. **Determinism:** a fixed 20 s event script at block sizes 1, 7, 64, 512 and seeded random sizes
   renders all 18 output channels identically, with static parameters (JUCE's formats deliver
   automation per block or sub-block); goldens per tier, matched within −100 dB of their energy
   (Settled 25). It needs an absolute 16-sample grid, sample-accurate events, no per-block state and
   no underrun.
8. **Flex** (`src/dsp/flex/NOTES.md`): (a) transparency at Speed 1 (Rhythmic TLSD ≤ 0.8 dB, Tonal
   ≤ 0.2 dB); (b) onsets of synthetic material within 5 ms at 0.75–1.5×; (c) strong onsets of the
   committed E-GMD excerpts at 0.75–1.5×, **Rhythmic** ≥ 90 % within 5 ms and none beyond 10 ms,
   Tonal reported; (d) a Flex voice starts within 1 ms of a plain voice (Tonal +12 st within 2 ms);
   (e) cost within budget, in cycles on the reference machine. M2: a strong onset the stretcher
   missed counts as beyond 10 ms (Settled 43); four rows fail and are held by name in ctest (8c
   `egmd-117` at 1.25× and 1.5×, 8d Rhythmic at +7 and +12 st); 8e void. M5: the four rows unchanged
   (no fix found; the gates step's threshold proposals are in `HISTORY.md`, M5, not applied); 8e
   measured at load ≤ 2 for the first time: 20 rows pass, 5 fail (*Performance budget*).
9. **Analysis:** root key, layer order, slicing and loop gates (*Analysis*) on the holdout half of
   the labelled material, measured once. M2: slicing, auto-loop, layers and crop pass; the root-key
   rows named under *Analysis* and zone per note on VSCO fail; Normalise on NSynth failed its first
   run (1.22 LU) and passes the run after the fix, which counts (Settled 49).
10. **Formats:** import → export → import round trips; `.agate` save → load → save byte-identical
    (1,000 generated documents); the importers against committed ConvertWithMoss expectations and
    FluidSynth renders; load reports complete; parsers fuzzed (truncated, bit-flipped and size-lied
    copies) without a crash or an over-read. M3: the round trips, reports and fuzzing pass for every
    format, with allocation within 4 × the input for all but SFZ, gated at 40 × parse and 256 ×
    import (Settled 65) with caps on includes, expansion and regions (Settled 51); FluidSynth gates
    the feature bank (37 of 37 pitch, 119 of 123 level, the four misses held by name, Settled 60);
    ConvertWithMoss was not run, replaced by hand-written expectations (not run, not passed); the SFZ
    cost row (≥ 20,000 regions/s) measured 82,812 at load 4.2, void; M5, valid (load 1.21, core 4):
    85,804 regions/s imported, 784,610 parsed: passes.
11. **State:** save, move the session folder, reload: samples found by relative path or fingerprint;
    renamed and moved files found, a replaced file marked, a deleted one silent; embedding
    round-trips every sample's XXH64. M0: the session state's round trip and restore rules pass.
    M3: relocation (a)–(e) 24 of 24 each on Linux (Windows and macOS not run); embedding round-trips
    every sample's XXH64 with the blob +1.04 % of the samples (bound 1 % + 4 kB); without it the blob
    holds no audio; damaged and newer states leave the instrument as it was; relink listing of 10,000
    files 0.020 s against 2 s.
12. **Perf:** cost per voice per tier at ratios 0.5, 1.02 (the 2× path), 2, 4 in cycles on the
    reference machine, through the engine, the copy path at r = 1 reported (*Performance budget*,
    its load rule); 64 voices at once; 64 streaming voices from disk with the loader's CPU and the
    worst time to empty. M2: every figure void (load average above 2). M3, the first valid run (load
    1.84): r 0.5 98.5 and r 1.02 99.6 cycles against 97.9, 64 voices 6.41 % against 6.4 %: open (#5).
    M5: r 0.5, 2, 4 and 64 voices pass in four valid runs; r 1.02 passes three and fails one (99.47):
    marginal, #5 open (*Performance budget*).
13. **Browser** (`src/formats/NOTES.md`, *Browser back end*): a folder of 10,000 files lists with no
    gap over 20 ms between the editor's frames and no audio-thread allocation; a preview starts
    within 50 ms of the click from an SSD (first non-zero output sample, page cache dropped); the
    preview voice never takes or changes a playing voice. M3 (through the `Browser` facade, load
    average 4.40, so the timed rows are void and want a quiet run): longest gap 17.5 ms, preview
    worst 13.4 ms, 0 steals with Out 2 bit-identical and 42 previews heard on Main, no audio-thread
    allocation. M5 (order keys, a 1 ms drain, Settled 95; load 1.33): passes, (a) 17.23 ms, preview
    12.6 / 33.7 ms (header unread / read) against 50. A preview over 50 ms is read
    again, four readings at most, unless the load average is known to be 2 or less; still late, it is void above 2 and
    fails where there is no load average to read (Windows). A tmpfs can't drop the cache (Settled 106, 118, #77).

## Milestones

| Phase | Deliverable |
|---|---|
| **M0: Scaffold + research** | Name screen (*Open* 1); `INSTRUMENT` in the CMake (Settled 7); `plugins/agate` on the generic editor with MIDI in and the outputs; NOTES for the player and interpolation (the tier study, measured), streaming, voices, Flex (the stretch library study, measured), expression (what JUCE 9 and clap-juce-extensions expose for CLAP note expressions and LV2 paths), analysis, each format; the corpus and its licences; the content licences |
| **M1: Engine** | Zones and groups with every rule, the player with its tiers (the rx crossfade and its hysteresis prototyped first), streaming, voices, filters, drive, envelopes, LFOs, matrix, macros, MIDI, MPE and CLAP note expressions, outputs; `.agate` save and load, the session's `Instrument` child; the **Bungee static target built on all three CI systems with one smoke test**, its NOTICE paragraph and MPL-2.0 text in `LICENSES.txt`; `AgateMeasure` with gates 1–7 and 12 |
| **M2: Analysis, Flex and Quick** | Root key, layers, auto-loop, crop, slicing, zone per note, normalise, file-name parsing; the NSynth exclusion list by ear; Flex per zone and slice with both types, Follow tempo, Speed and Render Flex, and the FIFO's 2× plane; Quick's four modes and the record path; gates 8–9 and the listening pass for Flex |
| **M3: Formats and state** | SFZ, SF2/SF3, `.multisample`, `.dspreset` import; SFZ and `.multisample` export; `.agatepack`; relink; session embedding; the preset manager's file-backed kind in `common/plugin/`; the browser's back end (listing, header reads, analysis cache, preview voice); the committed format test set with ConvertWithMoss expectations, parser fuzzing; gates 10–11, 13 |
| **M4: UI** | The kit move to `common/ui/workbench/` if not done (Settled 8); direction A (`docs/mocks/`, Settled 6) in the lane palette (Settled 33); Map, Wave, Mod, Quick, sidebar with Groups and Browser, keyboard, control bar, Advanced, status line; drag and drop; both themes; `src/ui/DESIGN.md`; snapshot tool and self-test; screenshots; editor perf |
| **M5: Ship v1.0** (the first release, 0.1.0 beta: Settled 85) | Manual, release notes, the content pack, Linux tarball, installer entry, clap-validator, CI on three platforms, host runs (Ardour, Bitwig, Reaper, Carla, Zrythm), listening pass, release (pushing and tagging left to the user) |
| **M6: 1.1** | `.exs` import if *Open* 3 clears |

Each milestone ends with its gates measured and a status line here. As with Halite and Basalt, the
build runs milestone by milestone by workflow (implement → independent reviews → fix → gate).

Each step's full entry is in `HISTORY.md`.

- **After a REAPER session, 2026-12-27: a loop's tempo from its length and name, roots of misnamed sets, units shown once, LV2 values and a
  typed pan at the zone's scope fixed.**
- **M5 done 2026-12-19: 0.1.0 prepared for Myzel Audio 0.5.0, not yet published: the manual and release notes, the factory pack (17 CC0
  instruments), the relink dialog and preview waveform, clap-validator and pluginval clean, Gates 12 and 13 pass
  at load ≤ 2; open: listening, hosts, Windows and macOS CI, Gate 8e (the note-on, Tonal off its root), Gates
  5, 8, 9's known rows, the first-release steps.**
- **M4 done 2026-12-19: the workbench editor, five views joined, Add modulation on every control, the
  Browser's drag, one sound opens in Quick; the three reviews' findings fixed, each held by a self-test check;
  editor at most 1.13 % of a core with 64 voices, idle paints nothing; six screenshots (Gate 13 (a) red on
  battery for M3's binary too).**
- **M3 done 2026-12-19 (Gate 10's ConvertWithMoss oracle not run; Gate 13's timed rows void under
  load).**
- **M2 done 2026-12-18 (Gates 5, 9 and 12 open in part; Gate 8 with four rows held).**
- **M1 done in part 2026-12-03 (Gates 5 and 12 open).**
- **M0 done 2026-12-02.**

## Plugin metadata (built in M0)

`src/plugin/NOTES.md`, *Plugin metadata* and *Buses*.

- **Code:** `Agte` (unused: Crln, Mlby, Umbr, Vrdn, Hlte, Bslt, Inkc, Ochr).
- **Name in hosts:** Hosts list it as "Agate Sampler" (`TYPE Sampler`, issue #13, 2026-12-03); file names, IDs, presets and settings keep "Agate".
- **VST3:** `Instrument|Sampler`.
- **CLAP:** `instrument`, `sampler`, `stereo` (checked against CLAP 1.2.7).
- **LV2:** `lv2:InstrumentPlugin` (from `INSTRUMENT`).
- **Buses:** MIDI in; audio input `Record` (stereo, off by default, not a main input in CLAP and
  VST3; LV2's ttl cannot say so); `Main` stereo out plus `Out 2` … `Out 9`, stereo, off by default.
  In CLAP every port is always active; mono Main is refused; a zone routed to a disabled output plays
  through Main.

## References

Moved to `REFERENCES.md`.

## Settled

Moved to `DECISIONS.md` (*Settled*), numbered as before: *Settled N* is entry N there. Where an
entry and a section above disagree, the entry rules; search it for the area you touch (`grep -n`).
New decisions are appended there.

## Open

1. **Name check for Agate** (Settled 3), the registers by hand: in the local `LEGAL.md` (*Agate*).
2. **The stretch library: closed in M0** (Settled 10, Bungee).
3. **Logic `.exs` import and Bungee's MPL-2.0 notice in binary releases:** in the local
   `LEGAL.md` (*Agate*).
4. **Who adds `INSTRUMENT`: closed in M0** (Settled 7, Agate did).
5. **CLAP per-note modulation and note expressions: closed in M0** (*Expression*): the wrapper
   exposes them when the processor opts in; MPE carries expression in every format.
6. **LV2 sample paths: closed in M0** (Settled 18, the fingerprint relink).
7. **Queue position:** after Basalt's M2–M5 or beside it. Agate moves the kit itself if needed
   (Settled 8), so nothing blocks Agate's M4.
