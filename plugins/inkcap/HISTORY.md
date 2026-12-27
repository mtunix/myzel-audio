# Inkcap: History

The full status entries PLAN.md summarises in one line each: what each step built, measured and
decided, in the order it happened. Kept local beside PLAN.md (.gitignore). Read it when PLAN.md or
a NOTES.md points here, or for a past measurement; PLAN.md holds the decisions and where things stand.

## Milestones

**Kept out of Myzel Audio 0.5.0, 2026-12-27.** Release notes, a site card and a line in the installers were prepared; the maintainer
took it out again: it is not ready and does not meet the quality standards yet. What it lacks was not named; ask before
the next attempt. The notes written for it are in git (`plugins/inkcap/docs/RELEASE_NOTES.md` at `1581466`).

**F1 grows the Tip into its manual section (#75), 2026-12-16: built, awaiting the maintainer's look at the cards and
the host check (REAPER, Ardour).** The face takes the kit's `TipManual`: every tip (the soft keys, the preset's name,
the seed line, Lock, Reroll, the padlock; 10 IDs in `ManualMap.tsv`) ends in its Manual line, and F1 or the
right-click entry grows it into the 340 px card in the glass's Tip palette, placed in the face beside the control
(Settled 62 for *a/b* and *undo*). JetBrains Mono Regular now comes from the shared kit (one copy per binary);
Medium stays Inkcap's. Self-test: the kit's `checkTipManual` at 75 and 100 % (10 cards, none over its control);
scenes 40–42.

**M0 status (2026-11-13): done.** `plugins/inkcap` via `myzel_add_plugin()` with
`GENERIC_EDITOR`, plugin code `Inkc` (provisional until *Open* 1), in the root CMake, the three CI
matrices and `CLAUDE.md`. The frozen parameter layout, 40 parameters, ranges and defaults in
*Settled* 14 and 15 (`src/plugin/Parameters`, `src/dsp/ModuleInfo`), each module a parameter group.
`SeedRng` and `SeedCode` in `src/dsp/common/` with their frozen specification
(`src/dsp/common/NOTES.md`) and golden values from an independent Python reference
(`tests/common/validation/seed_reference.py`); the word fold checked against Python's Unicode
15.0 tables for every code point (identical). Seed state in the processor (`src/plugin/SeedState`):
code and label in the state tree, Lock and history in the session, every seed action one undo
step, presets and A/B carrying the seed through `PresetFormat::stateProperties` (*Settled* 16, 17).
The chain frame (`src/dsp/chain/InkcapChain`): the latency-aligned dry path, Output and Bypass
fades, latency 3 samples reported from M0 on (*Settled* 18). Module notes for all six
(`src/dsp/modules/*/NOTES.md`). Measured: `InkcapTests` 28 test cases, `InkcapTests_common` 13,
all pass; pluginval at strictness 10 passes for VST3 and LV2 (pluginval has no CLAP host, and no
CLAP validator ran: the CLAP build is built, not validated). The siblings'
preset, state, undo, processor and parameter suites pass unchanged with the shared extension
(Cerulean 25 cases, Mulberry 12, Umber 12). Host programs (the factory presets as programs) wait
for the factory set (M4): one program until then.
**M1 status (2026-11-13): done.** The chain (`src/dsp/chain/InkcapChain`) runs all six modules in
their fixed order behind one interface (`ChainModule` in `src/dsp/modules/Module.h`), on a
song-position clock (`GridClock`) fed from the host's play head, with Mix (linear, *Settled* 20),
Output, Bypass and the constant latency of 3 samples, now carried by Crush's slot. **Glitch**
(Skip, Chew, Stall, Bend, Any) and **Warble** (Wow, Flutter, Drift; free and synced) are built
(their `NOTES.md` have the rules and the measured gates); Crush, Bits, Hiss and Room are honest
pass-throughs, each in its own directory with its own `InkcapTests_<m>` built from that module
alone, ready for three agents to build M2 in parallel (*Settled* 24). `CaptureBuffer` reads heads
through the input with no look-ahead (`common/dsp/Interpolators.h`, moved from Mulberry,
bit-identical: Mulberry's suites and golden renders pass). The editor's telemetry is a block of
atomics (`src/dsp/chain/Telemetry.h`, `src/dsp/chain/NOTES.md`). Damage and Chaos map through a
provisional curve (`src/dsp/DamageCurves.h`: `damage^0.75`, linear Chaos) for M3 to voice.
`tools/measure` (`InkcapMeasure`) prints every gate so far. Measured: Damage 0 nulls to the bit
(every module on, any Amount, Type, Chaos and Mix); every block size 1 … 4096 renders the same to
the bit; a render from bar 17 has bar 17's events and, at the defaults, differs by −150 dB after
500 ms (gate −80 dB; with Warble alone −100 dB and better); Glitch's events land on the grid to
the sample at 60–200 BPM with swing; Chaos 0 repeats exactly (Glitch) and is a pure LFO
(Warble: 0.1–0.2 % residual); the 3rd-difference crest stays at −62 … −75 dB on a 330 Hz sine
through glitch edges, Warble changes, Bypass, Mix and Output (gate −60 dB). CPU at 48 kHz stereo:
idle 0.07–0.16 %, Glitch and Warble at full Damage with every module on 0.7–1.1 % (Warble
0.4 % of it; Crush's 2x and the M2 modules still to come). Suites: `InkcapTests` 26 cases, `InkcapTests_common` 24,
`InkcapTests_chain` 11 (+1 `[.perf]`), `InkcapTests_glitch` 19, `InkcapTests_warble` 6, one each
for the four pass-throughs, all pass; pluginval at strictness 10 passes (VST3 and LV2).
**M2 status, Hiss and Room (2026-11-13): done.** **Hiss** (`src/dsp/modules/hiss/`) synthesises
its three beds from the seed and the song position: Vinyl (surface noise and a turning record's
crackle, dust that comes round for a few turns at low Chaos, scratches, rumble, all through the
RIAA playback curve), Tape (hiss through a playback head) and Hum (50 Hz hum and rectifier buzz,
Tone between them, over an amplifier's hiss); Tone tilts, Follow rides or ducks. **Room**
(`src/dsp/modules/room/`) has Closet (reflections and a smear), Room and Hall (reflections,
diffusion and an 8-line FDN modulated from the song position) and Spring (three dispersive
springs); Size in metres (Spring: its decay), Duck. Cerulean's `EarlyReflections`, `Fdn`,
`ReverbBlocks` and `DispersionCascade` moved to `common/dsp/` for it (namespace only; Cerulean's
227 tests, golden renders included, pass, and every algorithm's render is the same to the byte).
Measured (each module's `NOTES.md`): Damage 0 and Off exact; every block size the same to the
bit; Hiss from bar 17 identical after 500 ms; Room from a later bar within −108 dB once its tail
has rung down; the beds at their level within ±0.8 dB at every rate; Room's mid-band RT60 within
±10 % of its Size; exact silence after the ring time and no denormal output; no allocation in
`process`; golden renders per type. CPU at 48 kHz stereo (thread time): Hiss 0.21–0.31 %, Room
0.41 % (Closet) to 0.95 % (Room, Hall). Nothing listened to yet: the beds and spaces are voiced
by measurement, the ear comes in M3.
**M2 status, Crush and Bits (2026-11-13): done.** **Crush** (`src/dsp/modules/crush/`) runs its
four stages inside the 2x pair: Tape and Cassette (the shared Jiles–Atherton coating through
Mulberry's `TapeCore`, then a head's losses and bump that Damage wears in), Valve (one 12AX7
stage at circuit level, `TriodeStage` with Umber's values), Fuzz (our biased tanh clipper with
first-order ADAA). Each saturates the band below its split and normalises its small-signal gain
to unity; Drive reads in dB per type, Tone tilts around 1 kHz. Off and Damage 0 are the
3-sample ring, exact. **Bits** (`src/dsp/modules/bits/`) is a converter in Mulberry's
Holters–Parker `ClockedDomain`: Sampler 12 (26 kHz), Sampler 8 (16 kHz, filters at its
Nyquist) and Phone (300–3400 Hz, mu-law at 8 kHz); Rate in kHz, Depth in bits, Jitter as value
noise of the song time; its clock's phase is tied to the timeline. `ClockedDomain`, `TapeLosses`
and `TapeCore` moved to `common/dsp/` (namespace only; Mulberry's 123 tests pass and its golden
renders are the same to the bit, error energy zero). Measured (each module's `NOTES.md`): Crush's
aliasing at 7 kHz −1 dBFS, 44.1 kHz, everything at max: Tape −84.9, Cassette −82.6, Valve −105.8
dBc (gate −80); Bits against a 64x brute-force sampler within 0.0003 dB at the tone, aliases and
images; Damage 0 and Off exact; every block size the same to the bit; Bits from bar 17 −150 dB
after 500 ms; clicks −61 … −78 dB (Crush); exact zeros after silence; no allocation; golden
renders per type; pluginval at strictness 10 passes (VST3). CPU at 48 kHz stereo on a shared
machine: Crush Tape 1.20–1.23 % (budget 1.2 %: on the line), Valve 1.13 %, Fuzz 0.55 %; Bits
0.26–0.40 % (0.43–0.56 % with Jitter); every module at full Damage 2.5 % (budget 3 %), idle
0.05 %. Nothing listened to yet (M3).
**M3 status (2026-11-13): voiced by measurement; the listening pass is not done.** Every module
has its own Damage curve (`src/dsp/DamageCurves.h`) and maps its intensity so that equal steps
sound like equal steps, against targets stated in its `NOTES.md` and measured by
`InkcapCalibrate --voicing` (at Amount 100 %, Damage 25 / 50 / 100 %: Glitch 0.5 / 2 / 8 events a
bar at 1/16; Wow 6 / 14 / 34 cents; Tape at programme peaks 0.4 / 0.8 / 2 % THD; Sampler 12's top
15.7 / 13.7 / 10.9 kHz; the Hiss bed −45 / −36 / −22 dBFS; the Room wet −15 / −8 / −1 dB under the
dry) (*Settled* 45). Chaos moves every module: Crush's drive now wanders and Bits' jitter widens
(*Settled* 46). **Match** compensates from tables `tools/calibrate` measures through the real
chain: pink noise at −18 dBFS keeps its loudness within ±0.4 dB over the whole Damage range for
every type at its controls' defaults (the gate: ±1 dB), and within ±0.9 dB between the tables'
points except two corners where the +12 dB boost limit stops it (*Settled* 48). Measurement found
two flaws and both are fixed: Warble's head dulled the top octave once per cycle (3 dB at 12 kHz)
reading below 6 samples, so it now rests at 6 (latency 9, *Settled* 47); and the windowed sinc's
table was built on the audio thread's first read, so `prepare()` builds it now (*Settled* 50).
Golden renders exist for every module × type (Glitch and Warble new) and for the chain (the
defaults, every module); the M2 goldens were re-recorded for the intended sound change. Measured:
`InkcapTests` 32 cases, `InkcapTests_chain` 17, `_common` 24, `_glitch` 20, `_warble` 9, `_crush`
14, `_bits` 16, `_hiss` 12, `_room` 11, all pass; InkcapMeasure passes every gate but CPU, which
could not be judged (below); pluginval at strictness 10 passes for VST3 and LV2. **CPU** on this
machine was measured only under heavy load from other builds (load average 19–69 on 24 threads):
thread time at load 19, every module at its heaviest setting 3.5 %, the plan's configuration
2.6 %, Crush Tape 1.4 % (budget 1.2 %), Room's Hall 1.0 %; by instruction count (callgrind,
load-independent) the chain at full is 10 % lighter than at M2, when it measured 2.5 % on a
quiet machine, and idle is 2.6 % of the full chain. Still open: the listening pass, a quiet-machine
CPU run, Room's tank (a third of the chain's instructions) and Bits' shared domain (*Open*).
**M4 status (2026-11-13): done.** The glass face: `InkcapEditor` (`src/ui/`) on the shared
`EditorController`, with its own scale (75–200 % in the shared steps), frame clock and session
listener, the shared `InlineDialog` and `KitLookAndFeel`; `common/ui/` is unchanged (*Settled* 9).
The main page (the pad with seeded contour rings, the module rows, the wear matrix, the status
and seed line, the header's soft keys) lands on the mock's layout to the pixel; each module's page
has its type tabs, its controls as rows with typed entry and a line on what Damage makes of it,
Glitch's page the next 4 bars of events from the audio thread's own `glitch::eventAt`; the preset
browser has categories, search, the seed of every preset, save, rename and delete; the strip has
the six keys with LEDs, MIX and OUT, Lock and Reroll (*Settled* 27–31). `InkcapUiSnapshot`
renders 24 scenes (every page at Damage 0, 62 and 100) and its self-test makes 108 checks, all
pass; pluginval at strictness 10 passes for VST3 and LV2 with the editor. The factory set (written
after M3, *Settled* 32): 54 presets in the plan's ten categories (`src/plugin/FactoryPresets.cpp`),
each with its own seed word (its label: Pocket Cassette's seed is `pocket`), written in the
controls' own units and read through the parameters' parsers, and Init as every parameter's
default and the fresh seed; every preset plays finite and within −6 … +4 dB of the input (the
test's gate). They are the host's programs: on any thread a program sets the parameters and the
audio thread's seed at once and keeps Mix and the seed while their locks are on; the state tree
and the browser follow on the message thread (*Settled* 49).
**M5 status (2026-11-13): done, but for the release itself.** A review of M0–M4 through two lenses
(DSP; product, state and UI) found six DSP and six product problems; all are fixed and gated:

- **Mix combed** against Crush's minimum-phase pair (−18 dB at 17 kHz at Mix 50 %) and Bits'
  converter delay (−28 dB at 8 kHz): Mix's dry now takes the same phase (*Settled* 53, 54); every
  Crush and Bits type at Mix 50 % stays within 0.4 dB of the in-phase sum up to 0.4 fs.
- **Output and Mix crawled under automation** (a C2 fade restarted at each value): two-pole glides
  now follow at a constant 30 ms lag at any block size (*Settled* 59).
- **Glitch dropped every event on a jump's slot**, so a loop never glitched on its first slot;
  Chew, Stall and Bend now play there, and a host loop that wraps inside a block splits it at the
  wrap (*Settled* 57).
- **Room's Size steps clicked** on Room and Hall (−53 dB crest): a second pole (*Settled* 58).
- **The CPU gate measured a light setup**; it now measures each module at its heaviest, and the
  budget is restated (*Settled* 56).
- **Crush's aliasing gate held only at the top of Drive**: Tape reached −78.5 dBc in the middle of
  Drive, Cassette −75.7, and Chaos's wander crossed −80 at the top; the coatings and splits are
  retuned (all Drive under −82 dBc), the wander capped, Match recalibrated and the goldens
  re-recorded for the intended sound change (*Settled* 55).
- **Product:** typed entry on choices and switches no longer jumps to the first choice on text it
  does not understand, and names match in any case; a preset whose seed is not a code loads the
  fresh seed without a word (*Settled* 60); Glitch's bars follow the host's bar start after a
  signature change; a module row's drag gesture ends when the editor closes mid-drag; the vendor
  name is no longer written into the ⚙ menu; the screenshots name a factory preset.

The manual (`docs/MANUAL.md`, for musicians: every control, seeds, presets, the pages, keyboard and
mouse), the README (build, test, measure, calibrate, references), the screenshots (27, rendered by
`InkcapUiSnapshot` and looked at) and a fonts paragraph in the repository's NOTICE are written;
`tools/package.sh inkcap` builds the tarball. CI already builds and tests Inkcap on Linux,
Windows and macOS (M0). Measured at the end of M5: every Inkcap suite passes (161 tests), and in
a sibling build Cerulean (227), Mulberry (123) and Umber (116) pass too, golden renders included;
InkcapMeasure passes every gate but CPU, which this machine cannot judge: one run at load average
45–55 on 24 threads read idle 0.09 %, every module at its heaviest 3.5 %, Crush Tape 1.44 %
(thread time), the next at load 64 read 0.32 %, 8.3 % and 3.1 % for the same build; pluginval at
strictness 10 passes for VST3 and LV2. Not done, and not for an agent to do: the listening pass
(*Open* 2), a CPU run on a quiet machine (*Open* 3), the name check (*Open* 1), the version number
and the release.
