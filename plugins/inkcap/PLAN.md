# Inkcap: Project Plan

Beside this plan, read on demand: `DECISIONS.md` (the decision log, *Settled N*), `HISTORY.md` (full status entries). Each section moved there keeps a stub
heading here.

> Plugin: **Inkcap** (`Inkc`) · Vendor: **Myzel Audio** · First plugin of the
> **second lane**, beside [Umber](../umber), [Cerulean](../cerulean), [Mulberry](../mulberry),
> [Viridian](../viridian) and [Ochre](../ochre)

An open-source colour-and-damage effect: six modules that make a sound older, worse and more
interesting (noise, wobble, saturation, digital decay, small spaces and malfunctions). They run
behind two controls, **Damage** (how much) and **Chaos** (how unpredictable), on one XY pad.

The capability target is the *category* of lo-fi colour plugins like XLN's RC-20 Retro Color (one
macro over several character modules), plus a measured dose of the controlled chaos of plugins
like Freakshow Industries'. It is not as wild as those, and it stays musical. The modules, names,
look and presets are our own. We don't use "RC-20", "XLN", "Freakshow" or any hardware name in
the product, presets or marketing; they appear here only as references.

**What makes it ours:**

- **Chaos you can keep.** Every random thing comes from one **seed** and the song position.
  The same seed gives the same glitches at the same bars on every play, every bounce and every
  machine. You can **copy a seed, paste it** into another session or send it to a friend, or type
  a word as a seed. Lock it to keep it while you browse presets.
- **Two macros, one gesture.** Damage scales every module from clean to its set amount. Chaos
  turns steady, periodic wear into unpredictable wear. One XY pad moves both.
- **Malfunctions, not just colour.** The Glitch module plays the failures of real media (a CD
  that skips, tape being chewed, a transport that stalls, a sampler clock that sags) on the
  song's grid.
- **The family's engineering, a different face.** The DSP rules are the siblings': no
  allocation on the audio thread, no aliasing that wasn't designed in, bit-identical renders,
  no unintended clicks. The look is not theirs (*The second lane*).

## The second lane

The five siblings share one product language: a hardware panel, circuit- or mechanism-level
models validated against measurements, and a studio view. Inkcap starts a second lane with a
different promise:

| | Family (Umber … Ochre) | Second lane (Inkcap …) |
|---|---|---|
| Promise | the real thing, modelled | character, quickly, never boring |
| DSP | validated against hardware, physics, SPICE | the same building blocks where they fit, voiced **by ear**; no hardware-matching gates |
| Controls | many knobs on a relabelled panel | few, direct controls; the display does the explaining |
| Look | engraved panel + studio view | warm grey appliance with a dark glass display, one view |
| Randomness | seeded, invisible | only where a plugin is about it; then seeded, **visible and shareable** |

Shared with the family: `common/plugin/` (presets, A/B, undo, session), `common/dsp/` blocks,
the build, CI, packaging and every engineering gate that isn't a hardware match.

**The lane's two rules** (2026-11-12), for Inkcap and every plugin after it:

- **Names are mushrooms, never colours.** Myzel is the mycelium underground; the lane's plugins
  are what fruits above it: the visible, odd, playful part. Fungi also decompose, which is what
  these plugins do to a sound. A name is a real fungus (common name, not a Latin binomial), short,
  easy to say in English and German, not a deadly species, and checked for trademarks and audio
  name clashes before its plugin code is frozen.
- **One style: the glass face** (*UI*), and **no studio view**. A warm grey appliance body, one
  dark glass display that holds the plugin, display pages for detail instead of a second view, a
  thin physical strip of round keys and small knobs, an amber accent, no hero knob. What the
  display's main area shows is each plugin's own choice: Inkcap's XY pad, or a step grid, a
  waveform, a room seen from above. The XY pad is not a lane rule, and neither is randomness:
  control comes first, and chaos appears only where a plugin is about it. The kit starts in
  Inkcap's `src/ui/` and moves to `common/` when the second lane plugin needs it.

**Inkcap:** the shaggy ink cap digests itself into black ink within hours of picking: decay you
can watch, the Damage control in one image.

## Decisions

| Topic | Decision |
|---|---|
| Licence | **AGPLv3**, as the siblings (JUCE open-source licence) |
| Framework | **JUCE 9** (9.0.5), C++20, CMake + CPM, Catch2, from the repository root (`plugins/inkcap`, `myzel_add_plugin()`) |
| Platforms | **Linux first.** Windows/macOS from CI, unsigned |
| Formats | VST3, CLAP, LV2, Standalone. AU later with macOS |
| DSP approach | **Character modules from proven blocks.** The siblings' blocks (tape core, clocked sampling, transports, early reflections, FDN, triode stage) where they fit; simple, well-behaved designs of our own elsewhere. Voiced by ear against reference material; gates for behaviour, never for matching hardware. No samples shipped: Hiss is synthesised (*Settled*) |
| Randomness | **One 32-bit seed** per instance; every random value is a pure function of (seed, stream, position). Counter-based, position-addressable (*Seeds and determinism*) |
| Sample rate | Host rate. 2× (polyphase IIR, minimum phase, `Oversampler2x`) around Crush only |
| Latency | The 2× pair's group delay (3 samples) and Warble's rest (6 samples, where its head reads with the flat sinc): 9 samples, constant and reported to the host, also with the modules off (*Settled* 47). No look-ahead: Glitch never needs the future |
| Quality modes | **None** |
| Tempo | Host BPM and position; a BPM fallback (Standalone, stopped transport) |
| MIDI | None in v1 |
| Channel layouts | Mono → mono, mono → stereo, stereo → stereo |
| UI | **One view**: the glass face (*UI*). No studio view (*Settled* 4) |

## Controls

| Control | Behaviour |
|---|---|
| **Damage** (XY pad, X) | 0–100 %. Scales every module's effect from none (0: clean, *gates*) to its set Amount (100). The pad's puck; also the wear matrix |
| **Chaos** (XY pad, Y) | 0–100 %. 0: wear is steady and periodic (LFOs, regular glitch patterns). Up: drift, irregular crackle, glitches that land, last and pick their type at random. The pad's contour rings show how far it wanders |
| **Modules** | Six, in a fixed order (*Signal flow*). Each has On (its round key), Amount, Type and two or three own controls, shown on its display page |
| **Seed** | The code of the current chaos (`3F2A-91C7`). Copy, Paste, Reroll, Lock, History (*Seeds*) |
| **Mix** | 0–100 %, linear (*Settled* 20), against a dry aligned in latency and phase (*Settled* 53). Mix lock (shared) |
| **Output** | ±24 dB |
| **Bypass** | Soft key; latency-aligned, crossfaded |
| **Match** | Level match on/off (settings): output compensation so Damage changes character, not loudness (*gates*). Default on |
| **BPM** | Fallback tempo (settings), used when the host gives none |

### The modules

| # | Module | Types | Own controls | Built from |
|---|---|---|---|---|
| 1 | **Glitch** | Skip, Chew, Stall, Bend, Any | Rate (1/4 … 1/32, straight, dotted, triplet), Length, Groove | a 4 s capture buffer; `Interpolators`; Mulberry's `NoteValues` and groove |
| 2 | **Warble** | Wow, Flutter, Drift | Rate (free or synced), Depth spread (L/R) | short modulated delay (≤ 30 ms, `Interpolators`); wow/flutter components from Mulberry's `Transport` |
| 3 | **Crush** | Tape, Cassette, Valve, Fuzz | Drive, Tone | 2×: Jiles–Atherton core and `TapeLosses` (Tape, Cassette), `TriodeStage` (Valve), our own ADAA transistor clipper (Fuzz) |
| 4 | **Bits** | Sampler 12, Sampler 8, Phone | Rate, Bits, Jitter | Mulberry's `ClockedDomain` (sampling at clock instants with the sampler's own filters), quantiser; Phone: 300–3400 Hz band and μ-law at 8 kHz |
| 5 | **Hiss** | Vinyl, Tape, Hum | Tone, Follow (follows or ducks under the input) | synthesised: crackle (seeded impulse process with click shapes), rumble, hiss, mains hum with harmonics |
| 6 | **Room** | Closet, Room, Spring, Hall | Size, Duck | Cerulean's `EarlyReflections` and `Fdn` (moved to `common/dsp/` when needed), Cerulean's spring dispersion where it fits |

**Glitch types**, each a medium failing:

- **Skip:** a CD player's buffer sticks: the last 20–120 ms repeat 2–8 times, then playback
  jumps back to live (crossfaded). Chaos varies count and length.
- **Chew:** tape loses the head: high-end dropout (−6 … −30 dB above 2 kHz), level dip, a short
  pitch slur from the crinkle. Then it recovers.
- **Stall:** the transport stops and restarts: the read pointer's speed ramps to zero and back
  (tape-stop pitch fall), then catches up with live through a crossfade.
- **Bend:** the sampler's clock sags: pitch drops by 1–12 semitones for the event, returns with a
  glide.
- **Any:** each event draws its type from the seed (weights by Chaos).

Events sit on the Rate grid. Amount × Damage sets how many slots fire; Chaos sets how irregular
they are (0: every Nth slot, a fixed pattern; 100: probability per slot, random type and length).
Every edit has a ≥ 1 ms window: glitches are abrupt, never clicky.

### Parameter IDs

Frozen from M0: `damage`, `chaos`, `mix`, `output`, `bypass`, `match`, `bpm`; per module
`<m>On`, `<m>Amount`, `<m>Type` and its own: `glitchRate`, `glitchLength`, `glitchGroove`,
`warbleRate`, `warbleSync`, `warbleSpread`, `crushDrive`, `crushTone`, `bitsRate`, `bitsDepth`,
`bitsJitter`, `hissTone`, `hissFollow`, `roomSize`, `roomDuck` (`<m>` = `glitch`, `warble`,
`crush`, `bits`, `hiss`, `room`).

The seed is **not** a host parameter: a 32-bit value doesn't survive a normalised float, and
automating it makes no sense. It lives in the state tree (`seed`), so sessions, presets and A/B
carry it.

## Seeds

- **Code:** 8 hex digits shown as `3F2A-91C7`. Copy puts exactly that text on the clipboard.
- **Paste** accepts `3F2A-91C7`, `3f2a91c7` or `0x3F2A91C7` as that seed. **Any other text** (a
  word, a song title) is hashed to a seed: FNV-1a 32 over the trimmed, lower-cased UTF-8. The
  word is kept as the seed's label (`seed "thrift" 8719-8E02`). The hash is frozen, with test
  vectors: a word must give the same seed in every version. Empty or whitespace-only text does
  nothing (the display says so).
- **Reroll:** a new seed from system entropy (message thread).
- **Lock:** while on, loading a preset keeps the current seed (as the Mix lock keeps Mix). Stored
  in the session, not in presets.
- **History:** the last 8 seeds of the session, in the seed menu, so a Reroll is never lost.
- **Undo:** every seed change (paste, reroll, history pick) is one undo step: an `UndoableAction`
  in the shared `UndoManager` (`ParameterUndoRecorder` covers parameters only).
- **Where:** the seed line in the display (click: menu with Copy, Paste, Type a word…, Reroll,
  Lock, History), Ctrl/Cmd+C and +V while the display has focus, and the Lock / Reroll keys.
- A new seed takes effect at the next grid slot, so changing it never clicks.

## Seeds and determinism

- **Counter-based random numbers:** `rand(seed, stream, index)` is a SplitMix64-style hash of the
  three, not a running generator. Each module and purpose has its own stream ID (frozen). Nothing
  depends on how many numbers were drawn before.
- **Position-addressable:** event decisions use the grid slot index from the host's PPQ position;
  continuous wander (Drift, crackle density, jitter) is value noise evaluated at the timeline
  time. So starting playback at bar 17 gives exactly the glitches that bar 17 had when playing
  from bar 1, a DAW loop repeats its glitches, and offline equals realtime.
- **No transport** (stopped host, Standalone): a free-running position from the BPM fallback,
  counted from the first processed block.
- **Changing tempo** keeps slot indices (PPQ-based); a tempo map changes timing, not which slots
  fire.
- Reset in `prepareToPlay`; renders are bit-identical for any block size.

## Signal flow

```
in ─► [Glitch] ─► [Warble] ─► ↑2× [Crush] ↓2× ─► [Bits] ─► (+ [Hiss]) ─► [Room]
   ─► Match ─► Mix (vs the dry aligned in latency and phase) ─► Output ─► Bypass ─► out
```

- **Order:** the malfunction happens to the source; everything after it is the medium playing it
  back. Hiss joins after Bits so the noise floor itself isn't bit-crushed, and before Room so the
  noise sits in the same space. Fixed in v1; reordering is an M6 candidate (*Settled*).
- **Damage** maps each module's Amount through a per-module curve (voiced in M3) so that 0 is
  exactly bypass for every module and the middle of the pad is already musical.
- **Module On/Off** crossfades (20 ms). Off modules cost (next to) nothing; Crush's latency is its
  clean path's 3-sample ring and Warble's its 6-sample rest, so it never changes (*Settled* 42, 47).
- **Match:** per-module gain compensation from calibration tables over each module's type, two
  controls and intensity (Glitch: the share of slots that fire) (`tools/calibrate`, K-weighted
  loudness of pink noise, as Umber's Auto), summed, smoothed, boosts capped at +12 dB
  (*Settled* 48).
- **Stereo:** Glitch events hit both channels together; Warble's Spread decorrelates L/R; Bits
  and Crush are per channel; Room is stereo. Mono in → stereo out widens only through Warble's
  Spread and Room.
- **Denormals:** FTZ/DAZ plus flushing in filter and reverb states, as the siblings.
- `getTailLengthSeconds()` covers Room's tail and Glitch's longest repeat.

## UI: the glass face

Decided from four rounds of mocks (artboard
**M4 · Glass face**). Not the family's panel kit; its own small kit in `src/ui/`.

- **Body:** a warm grey appliance (≈ #e8e5de) with a rounded bezel. Almost all of the face is one
  **dark glass display** (≈ #222225, a faint top reflection). Below it, a thin physical strip:
  six round module keys (pressed = on, with an LED), small Mix and Output knobs, Lock and Reroll
  pills.
- **Accent:** amber (≈ #f5c26b) inside the display only: the puck, values, lit wear dots. Bypass
  uses a caution colour apart from it. No big knob anywhere.
- **Type:** Inter (the kit's) for names, a monospaced face for display text and values (JetBrains
  Mono, OFL; bundled like Inter).
- **Display pages:**
  - **Main:** the XY pad (Damage →, Chaos ↑; corners *fresh*, *worn*, *unstable*; amber puck,
    contour rings for the wander), the module list as display rows (dot, name, type, amount
    bar), the **wear matrix** (a dot grid that lights up with Damage), and a status line (sync,
    seed).
  - **Module page:** clicking a module row turns the right half into that module's page: type
    tabs, its controls as rows with typed entry, and for Glitch the next 4 bars of events. The
    XY pad stays visible.
  - **Presets:** the whole display becomes the browser (categories, list, search, save, rename,
    delete), from the *presets* soft key.
- **Header:** soft keys at the top of the display (*presets*, *a/b*, *undo*, *bypass*, *⚙*), the
  preset name and the seed line. Inkcap has its own editor, not the shared `PluginEditor` with its
  `HeaderBar` (*Shared infrastructure*). The ⚙ menu holds the mix lock, the window size and the
  seed settings.
- **Interaction:** drag the puck (fine with Shift, double-click resets to 0/0); arrow keys move it
  when focused; in the accessibility tree the pad is two sliders, Damage and Chaos. Every
  display value takes typed entry (double-click).
- **Damage 0 vs 100:** at 0 the display is calm (no lit wear dots, rings tight); at 100 the wear
  matrix is full and the module bars show their full amounts. No visual glitch effects on the
  display itself: the chaos is heard, the display stays readable.
- Base size ≈ 928 × 568 (the M4 face), scalable 75–200 % in the shared editor's steps. Grid,
  tokens and states go into `src/ui/DESIGN.md` at M4.

## Presets

About 50 factory presets, each with its own seed, by use: **Utility** (Init, Clean through,
Seed explorer), **Tape & Cassette**, **Vinyl**, **Lo-fi beats**, **Broken** (Glitch-led),
**Spaces**, and by source: **Drums**, **Keys**, **Vocals**, **Guitar**. User presets, A/B and
the mix lock from the shared `PresetManager`; the seed Lock works like the mix lock.

## Shared infrastructure

- `common/plugin/`: `PresetManager`, `AbCompare`, `ParameterUndoRecorder`, `sessionState` as-is.
  New: a **lockable state property** next to lockable parameters (the seed Lock), and a hook to
  put non-parameter state (seed, seed label) into presets. Both are small extensions of
  `PresetFormat`, done so the siblings' presets load unchanged (their tests stay green).
- `common/ui/`: **no change.** Inkcap's editor (`InkcapEditor`, in `src/ui/`) is built on
  `EditorController` (presets, A/B, undo, parameter access) and uses `InlineDialog` and
  `KitLookAndFeel` for prompts and menus, and the kit's `LockBadge` for the clickable mix-lock
  padlock after MIX (2026-12-03, issue #11). It brings its own scaling, frame clock, session
  listener and header, about the size of `PluginEditor`. The shared editor stays as it is:
  `PluginEditor` is built around `HeaderBar` (the scale menu, the view switch), and the shared
  self-test (`runEditorChecks`) checks the header's keys in every plugin, so a header-less
  option would add special cases to code that every sibling runs. Inkcap's self-test runs its
  own checks of presets, A/B, undo and the mix lock through the soft keys. The editor moves to
  `common/` with the rest of the lane kit when the second lane plugin needs it.
- `common/dsp/`: moved there when Inkcap first needs them, each move bit-identical for the
  sibling (full gate): Mulberry's `Transport`, `ClockedDomain`, `Interpolators`, `NoteValues`,
  `TapeLosses`; Cerulean's `EarlyReflections` and `Fdn`.
- New in Inkcap (`src/dsp/common/`): `SeedRng` (counter-based hash, streams, value noise), `SeedCode`
  (format, parse, word hash), `GridClock` (PPQ → slot index, fallback clock, groove),
  `CaptureBuffer` (Glitch's read pointers with speed ramps and crossfades).

## Performance budget

At 48 kHz, stereo, one core (restated in M5, *Settled* 56): idle ≤ 0.2 %; every module on at full
Damage at the default types **≤ 3 %**; every module at full Damage at its heaviest type (Glitch
Any, Warble Drift with Spread, Crush Tape, Bits Sampler 12 with Jitter, Hiss Hum, Room Hall at
its largest) **≤ 4 %**; Crush alone at Tape ≤ 1.5 %. `InkcapMeasure cpu` gates all four, as do the
`[.perf]` tests, which also report them per module; CPU time is the thread's own where the platform counts it.
By instruction count (callgrind, M5, per stereo host sample at full Damage, heaviest types):
Room's Hall 3,980, Crush's Tape 2,600, Bits' Sampler 12 with Jitter 2,530, Hiss 900, Warble 800,
Glitch 500; Mix's matched dry 920 while Mix is below 100 % with Crush's Tape on (nothing at 100 %).

## Measurement and quality gates

`tools/measure` (`InkcapMeasure`) renders through the real chain and checks these; each gate is a
function in `tests/support/GateRows.h` that states its limits once, and `InkcapTests_chain` runs
the same functions on reduced grids (`InkcapMeasure all --quick`).

- **Damage 0 is clean:** each module alone and every module on, at any Amount, Type, Chaos and
  Mix, output equals the latency-aligned dry to the bit (null test, *Settled* 61) at 44.1 – 192
  kHz, Hiss included (it fades to exact silence at 0).
- **Determinism:** same seed, input and position → bit-identical output for block sizes 1–4096.
  A render started at bar 17 has the same Glitch event list as bar 17 of a render from bar 1, and
  matches it within −80 dB after 500 ms of identical input.
- **Seeds:** code round-trip (copy → paste) exact for random seeds; word-hash test vectors; Lock
  keeps the seed across preset loads; seed changes undo and redo.
- **Chaos 0 is periodic:** the Glitch event list repeats with the pattern's period; Warble is a
  pure LFO.
- **No unintended clicks:** module on/off, type changes, seed changes, glitch boundaries, bypass:
  3rd-difference crest ≤ −60 dB on sines (Bits excepted, whose steps are the sound).
- **Aliasing:** Crush at every Drive (and at max Drive with Chaos), 44.1 kHz: alias products
  ≤ −80 dBc (*Settled* 55). Bits aliases only as its
  modelled sampler does (its filters on: matches the `ClockedDomain` reference).
- **Match:** loudness of pink noise within ±1 dB over the whole Damage range per module, Match on.
- **Silence:** Hiss off and silence in → exact silence out once Room decays; no denormal CPU
  spike.
- **Tempo:** events land on the grid at 60–200 BPM, with tempo changes and loops in the host.

- **Mix:** at 50 %, each module at a light Damage: within ±1 dB of the in-phase sum of wet and dry
  up to 0.4 fs (*Settled* 53).

Plus the family gates: no zipper noise under fast automation; every channel layout; state
round-trip (seed included); bit-identical offline renders; pluginval at strictness 10; golden
renders per module × type from fixed input and seed; Reaper, Bitwig and Ardour on Linux.

## Voicing process (per module)

1. Pick references (records, tapes, broken gear we own) and write down what the module should
   do at 25, 50 and 100 % Damage.
2. Build it from the blocks; check the engineering gates.
3. Play it on drums, keys, vocals and full mixes; tune the Damage curve and the type defaults.
4. Lock with golden renders; write the module's factory presets.

## Milestones

| Phase | Deliverable |
|---|---|
| **M0: Scaffold** | `plugins/inkcap` with `GENERIC_EDITOR`, Catch2, pluginval passing in every format; root CMake, CI and `CLAUDE.md` entries. Frozen parameter layout. `SeedRng`, `SeedCode`, seed state, Lock and undo in the processor, with tests |
| **M1: Frame + Glitch** | Chain, Damage and Chaos mapping, `GridClock`, `CaptureBuffer`, Mix, Bypass, latency; **Glitch** (all types) and **Warble** end to end; `tools/measure`; the determinism and Damage-0 gates |
| **M2: Colour** | **Crush** (2×), **Bits**, **Hiss**, **Room**; sibling blocks moved to `common/dsp/` (bit-identical); golden renders; perf pass |
| **M3: Voicing** | Damage curves, Match calibration (`tools/calibrate`), type defaults; listening pass (by measurement done; by ear open) |
| **M4: UI** | The glass face: `InkcapEditor` on `EditorController` with its own header, XY pad, module pages, wear matrix, preset browser, seed line and menu; ~50 presets; `src/ui/DESIGN.md`; screenshots |
| **M5: Ship v1.0** | Review fixes; manual, Linux tarball, CI on all three platforms; first release (by hand) |
| **M6: Later** | Module reordering; Reverse glitch; MIDI-triggered glitches; a share code for the whole setting; AU |

Where each step stands, one line each; the full entries, with every measured number, are in HISTORY.md (*Milestones*).

- **M0 status (2026-11-13): done.**
- **M1 status (2026-11-13): done.**
- **M2 status, Hiss and Room (2026-11-13): done.**
- **M2 status, Crush and Bits (2026-11-13): done.**
- **M3 status (2026-11-13): voiced by measurement; the listening pass is not done.**
- **M4 status (2026-11-13): done.**
- **M5 status (2026-11-13): built; not released. The maintainer kept it out of Myzel Audio 0.5.0 (2026-12-27): it does not meet the quality
  standards yet.**
- **F1 grows the Tip into its manual section (#75), 2026-12-16: built, awaiting the maintainer's look at the cards and the host check.**

## Repository layout

```
plugins/inkcap/
  CMakeLists.txt       project() + myzel_add_plugin(Inkcap …)
  src/plugin/          Processor, parameters, state (seed, lock, history)
  src/dsp/             ModuleInfo (names, types, ranges), DamageCurves
  src/dsp/common/      SeedRng, SeedCode, GridClock, CaptureBuffer, Crossfade
  src/dsp/chain/       InkcapChain: module order, Match (Match.h, generated MatchTables.h), Mix
                       and its matched dry (MatchedDry.h), latency; Telemetry; NOTES.md
  src/dsp/modules/     Module.h (the interface); glitch/, warble/, crush/, bits/, hiss/, room/
                       (each its <Name>Module, <Name>Controls read-outs and NOTES.md)
  src/ui/              InkcapEditor, the glass-face kit, pages, DESIGN.md
  tests/               processor (JUCE); common/, chain/ (gates, perf), modules/<m>/: no JUCE;
                       support/ (ModuleHarness, ChainGates, Analysis); golden from M2
  tools/               measure/ (InkcapMeasure), calibrate/ (InkcapCalibrate: Match's tables, the
                       voicing ladder), ui_snapshot/ (M4); unicode/
  docs/                MANUAL.md, screenshots
```

## Lane ideas (after Inkcap)

Brainstormed 2026-11-12. Each keeps the glass face and has no studio view; the display's main
area is the plugin's own. Control first: randomness only where noted. Names unchecked
(trademarks, audio name clashes); Morel and Chanterelle are likely taken somewhere.

| Name | What it does | The display | Control vs. chance | Fungus |
|---|---|---|---|---|
| **Morel** | Beat mangler: stutter, gate, filter steps, reverse, pitch jumps on the song grid | Step grid over 1–4 bars, one lane per effect, drawn by hand | Drawn; optional *Vary* amount | wrinkled, folded |
| **Puffball** | Granular cloud: grains of the input, pitched, reversed, frozen | The captured waveform, the grain window, grains flying out | Position, size, density, pitch set; Spray is a dial | releases a spore cloud when struck |
| **Chanterelle** | A small choir from one voice: harmonies and doubles locked to a key | Voice rows (interval, formant, pan, timing), key/scale strip | Fully set; Humanize is timing, not chance | *chanter*: to sing |
| **Jelly Ear** | Spatialiser: place and move sounds around the head | Top-down room, listener in the middle; drag the source, draw its path | Deliberate | looks like an ear |
| **Lichen** | Ensemble and doubler, subtle width to seasick | The copies as lines over time, drifting apart | Drift is a chosen shape (slow LFOs) | a symbiosis: two organisms as one |
| **Maitake** | Grooving modulation: auto-pan, tremolo, filter wobble that follow the beat | One-bar curve editor per target, swing visible | Drawn or picked | Japanese: "dancing mushroom" |
| **Enoki** | Extreme time-stretch: a moment becomes an evolving pad | Waveform with the freeze region and the stretch | Fully set | long, thin, grown in the dark |
| **Stinkhorn** | Rude fuzz: sputter, octave, gating, a broken speaker | Transfer curve with the signal moving across it | Fully set | loud, smelly, hard to ignore |

**Ranking:**

1. **Morel:** reuses most of Inkcap's engine (`GridClock`, `CaptureBuffer`, seeds for *Vary*);
   a drawn step grid is full control. With Inkcap it reads as a deliberate pair (wear, rhythm).
2. **Puffball:** fits the waveform display; `GrainVoice` is already in `common/dsp/`.
3. Later: **Jelly Ear** (the style's widest stretch: a room map; needs careful HRTF
   validation), **Chanterelle** (pitch-shifted voices are a big DSP job).
4. Probably not: **Stinkhorn** (too close to Umber; could be a Crush type in Inkcap instead),
   **Enoki** (Cerulean's ambient territory).

### Name screening (2026-11-12)

Moved to the local `LEGAL.md` at the repository root (kept out of the repository).

## Settled

Moved to `DECISIONS.md` (*Settled*), numbered as before: *Settled N* is entry N there. Where an
entry and a section above disagree, the entry rules; search it for the area you touch (`grep -n`).
New decisions are appended there.

## Open

1. **The name and the vendor name**, checked by hand before the release: in the local
   `LEGAL.md` (*Inkcap*, *Vendor name*).
2. **The listening pass (M3).** Every module is voiced by measurement against stated targets;
   nobody has listened. Drums, keys, vocals and full mixes through each module and each preset,
   then the curves, levels and the presets adjusted (golden renders and Match re-recorded with
   them).
3. **CPU on a quiet machine.** M3's and M5's numbers come from a machine loaded by other builds
   (M5: load average 45–55 on 24 threads). Against the restated budget (*Settled* 56): if it does
   not hold, Room's tank (a third of the chain: a half-rate late field, fewer input allpasses) and
   Bits' shared domain (its per-period complex exponentials; Mulberry's renders are locked to
   them, so an additive incremental path).
4. **CLAP validation.** The CLAP build is built but never validated: pluginval has no CLAP host,
   and no clap-validator ran here. Before the release: clap-validator, and a CLAP host (Bitwig,
   Reaper) by hand.
5. **Hosts by hand.** The family gate "Reaper, Bitwig and Ardour on Linux" has not been run: the
   editor, automation, programs, loops and the seed's copy and paste in real hosts.
