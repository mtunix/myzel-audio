# Engine: instrument, voices, modulation, events

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The specification of Agate's engine (`PLAN.md`, *Engine*, *Expression*, *Two depths*, *Gates* 1, 4,
5, 7, 12): the data model handed to the audio thread, note-on and zone selection, the voice and its
filters, drive, envelopes and LFOs, the mod matrix, event timing, the click-free rules, the outputs,
and the M1 test plan. The sample player (interpolation, loops, tiers) is `../player/NOTES.md`; the
streaming layer under it is `../stream/NOTES.md`; what reaches the processor from each plug-in format
is `../../plugin/NOTES.md`. Product names appear only here and in `PLAN.md`.

Status: M0 specification, nothing built; reconciled with the other M0 NOTES on 2026-12-02 (the M0
integration). **This file defines the semantics and units of every instrument field**; the `.agate`
spelling of each and the importers' conversions are `../../formats/NOTES.md`, which follows this
file. Engine control (snapshots, selection, voices, events, MIDI and MPE decoding, outputs,
telemetry) was built in M1 part a on 2026-12-03 against test doubles for the player, the voice DSP
and the stream; its decisions beyond this specification are *Implementation*. The same day's
integration joined it to the real areas in the processor (`INTERFACES.md`, *Joined in M1*). Each statement is
marked where it matters:

- **source**: read in the cited document or source file, at the place given;
- **measured (simulation)**: computed in this M0 run with Python 3, NumPy 1.26.4 and SciPy 1.11.4
  at 48 kHz in double precision, by the method given beside the numbers (scripts in the M0
  session's scratchpad, not kept; each set-up is described well enough to repeat). M1 repeats them
  through the real engine in `AgateMeasure`;
- **Agate's design**: our choice, with the reason;
- **inference**: reasoning from sources, not measured;
- **not verified**: looked for and not found, or not read.

## Sources

| Source | What it gives | Read |
|---|---|---|
| sfizz, `src/sfizz/` at commit `f5c6e29` (2025-03-17; repository archived 2026-06-21), BSD-2 | `VoiceStealing.cpp` (first, oldest, envelope-and-age stealers), `VoiceManager.cpp` (polyphony checks per region, group, set and engine; overflow voices; default stealer), `Config.h` (constants: 16-sample filter control interval, 1.5× overflow voices, age and power coefficients 0.5), `Defaults.cpp` line 45 (`offTime` 6 ms), `Voice.cpp` (`off()`, `fillWithData()`), `ADSREnvelope.cpp` (exponential decay and release reaching e⁻⁹ at the set time), `modulations/ModId.h` (per-cycle and per-voice, additive and multiplicative targets) | read, the files and lines named; behaviour taken, no code |
| Shortcircuit XT, `src/scxt-core/` at commit `9a98426` (2026-11-30), MIT outside `libs/` | `configuration.h` (`blockSize` 16), `voice/voice.h` (termination fade: 8 blocks at 48 kHz, scaled with the rate), `voice/voice.cpp` (output amplitude: velocity sensitivity as a linear mix, the termination step applied per block and interpolated, amplitude cubed, CLAP volume and pan note expressions applied directly), `engine/group_triggers.h` (key switch latch and momentary, round robin cycle, random and shuffle with per-kind sets, release triggers with a linear countdown, AND/OR/NOT conjunctions) | read, the files named; the voice manager lives in the `libs/sst` submodule, not cloned, **not read** |
| CLAP 1.2.7, `include/clap/events.h` (from clap-juce-extensions in the CPM cache) | note on, off, choke and end semantics; note expressions are statements of value, with ranges: volume 0 < x ≤ 4 (plain = 20·log x), pan 0…1 (0.5 centre), tuning −120…+120 semitones, vibrato, expression, brightness, pressure 0…1 | read |
| `common/dsp/Filters.h` (`TptSvf`, `prewarp`), `common/dsp/Blocks.h` (`Smoother`, `LinearRamp`, `Rng`), `common/dsp/Oversampler2x.h` (`Oversampler2x`, `LinearPhaseHalfBand`), `common/dsp/GrainVoice.h` | the shared blocks this engine builds on | read |
| The gate kit's `common/testing/Signals.h` (`clickCrestDb`, Halite's before #67); Halite's `ClickTests.cpp`; Basalt's `src/dsp/dynamics/NOTES.md` (*Clicks*), `tests/AllocationTests.cpp`, `tests/GoldenTests.cpp`; both `src/plugin/PluginProcessor.cpp` | the siblings' click metric (peak of the third difference over the RMS, gate −60 dB), allocation counting, goldens, the per-block settings snapshot | read |
| A. Simper, *Linear Trap Integrated SVF* (Cytomic, 2013/2016) | the SVF's outputs and the bell mixing | via `Filters.h` and Halite's `src/dsp/detector/NOTES.md`; not re-read |
| V. Zavalishin, *The Art of VA Filter Design* (rev. 2.1.0) | TPT one-poles and the ladder's zero-delay feedback | record only; the ladder equations below are derived here, checked against the analogue prototype numerically, not against the book |
| J. Parker, V. Zavalishin, E. Le Bivic, *Reducing the Aliasing of Nonlinear Waveshaping Using Continuous-Time Convolution*, DAFx-16 | first-order antiderivative antialiasing (ADAA) | record only; the formula below is the standard first-order form, its effect measured here |
| MIDI Association, *MIDI Polyphonic Expression* (MPE) 1.0 | zones, member channels, per-note bend, pressure and CC 74 | record only (not opened); what this file states of MPE is the common reading, marked inference |

## Conventions

- **Sample rate:** everything runs at the host rate `fs`. Times are stored in seconds or
  milliseconds and turned into coefficients at `prepare()`, never stored as coefficients.
- **Control tick:** 16 samples. Ticks sit on an absolute grid: tick k starts at absolute sample
  16·k, counted from the engine's last `reset()` (*Event timing*).
- **Levels:** linear gain unless a field says dB. `dbToGain (0)` returns exactly 1.0f.
- **Pitch** in semitones (st); cutoff in semitones on the MIDI scale, `p = 69 + 12·log2 (f/440)`.
- **Precision:** filter, envelope and smoother states in double; the audio path multiplies in
  float, as the siblings.
- **Unity stays exact** (**Agate's design**, for Gate 1): any stage at its neutral setting is
  skipped, never multiplied by 1.0f (under DAZ, `x·1.0f` flushes a denormal sample to zero, measured
  in `../player/NOTES.md`, *The identity*); every smoother starts at its target, so a constant target
  gives the target to the bit.

## Data model

Instrument → Group → Zone, plus the instrument's sample table. The message thread owns the editable
model; the audio thread sees only an immutable **engine snapshot** built from it (*Snapshots*).

### Identifiers

- **Document IDs** (zones, groups, samples, matrix slots) are strings, unique within the
  instrument, written once and never changed (`../../formats/NOTES.md`, *Conventions*: a one-letter
  prefix and 8 hex digits from a random 32-bit number). Random strings let instruments merge
  (dropping one instrument into another) with a collision check instead of a renumbering; a
  collision on merge or paste gives the copy a new ID. There is no `nextId`.
- **Run-time handles:** when the model loads an object it gives it a `uint32` handle from a
  process-wide counter, never reused while the process runs; 0 means "none". The audio thread sees
  only handles. Inside a snapshot, zones and groups are dense arrays, and a snapshot maps handle →
  index with a sorted array (binary search on the audio thread at a swap only).

### Instrument

| Field | Type | Range | Default | Note |
|---|---|---|---|---|
| `name` | string | | "Untitled" | |
| `groups` | ordered list of Group | 0…512 | one group | order = selection order and display order |
| `samples` | list of SampleRef | | | path (relative and absolute), fingerprint, file info: `../stream/NOTES.md` |
| `filter[2]` | Filter | | F1 Off, F2 Off | *Filters* |
| `routing` | enum serial, parallel | | serial | |
| `blend` | float | 0…1 | 1 | *Filters*, routing |
| `drive` | float | 0…1 | 0 (off) | *Drive*; one stage per voice, before both filters |
| `env[3]` | Envelope | | ENV 1 the amplitude | *Envelopes* |
| `lfo[4]` | Lfo | | *LFOs* | |
| `matrix[24]` | Slot | | slots 1–3 preset, rest empty | *Mod matrix* |
| `polyphony` | int | 1…256 | 64 | the cap |
| `flexPolyphony` | int | 1…64 | 16 | Flex voices (`../flex/NOTES.md`, M2) |
| `glideMode` | enum time, rate | | time | *Mono, legato, glide* |
| `velocityCurve` | preset or breakpoints | | `square` | *Envelopes*, velocity |
| `keySwitchLo`, `keySwitchHi` | int | 0…127, or none | none | keys that act as switches and never sound |
| `keySwitchDefault` | int | in the range | `keySwitchLo` | the switch in force after loading when none is latched |
| `keySwitchLatched` | int | in the range, or none | none | the switch latched (mode *last*) when the instrument was saved; in force after loading instead of `keySwitchDefault` (*Implementation*, *The latch across loads*) |
| `bendUp`, `bendDown` | int st | 0…96 | 2, 2 | channel bend |
| `mpe` | enum off, lower, upper, both | | off | *Expression*; an incoming RPN 6 overrides it for the session |
| `mpeBend` | int st | 0…96 | 48 | member-channel bend range |
| `articulationCc` | int | −1 (none), 0…127 | −1 | *Selection rules*, articulation |
| `volumeCcs` | bool | | on | CC 7, 10, 11 (*Expression*) |
| `seed` | uint32 | ≠ 0 | 0x41474154 | the random sources (*Event timing*) |
| `macroNames[8]` | string | | "Macro 1"… | |

The instrument-level values of the host parameters (`PLAN.md`, *Parameters*: Volume, Pan, Tune,
Glide, Polyphony mode, Macros, filter 1 and 2 cutoff and resonance, amp ADSR) live in the host
parameters, in the parameters' own units and ranges (`../../plugin/NOTES.md`, *Parameters*), and are
stored once in the `.agate`'s `globals` object, never duplicated in the instrument's own fields;
loading an instrument sets them as a preset does. Quality is not instrument data (the machine's
choice, saved with the session only). The engine reads them once per block (*Global parameters*).

### Group

| Field | Type | Range | Default |
|---|---|---|---|
| `id`, `name` | string, string | | |
| `levelDb` | float dB | −96 (= −∞) … +12 | 0 |
| `pan` | float | −1…+1 | 0 |
| `output` | enum | Main, Out 2…Out 9 | Main |
| `mute`, `solo` | bool | | off |
| `crossfadeCurve` | enum | linear dB, linear gain, equal power | equal power |
| `crossfadeSource` | enum | velocity, CC n, macro n | velocity |
| `rules` | Rules | *Selection rules* | all off |
| `trigger` | enum | attack, release | attack |
| `releaseDecay` | float dB/s | 0…96 | 0 |
| `releaseVelocity` | enum | note-on velocity, release velocity | note-on |
| `releaseIgnoresSustain` | bool | | off |
| `voiceLimit` | int | 0 (none), 1…256 | 0 |
| `notePolyphony` | int | 0 (unlimited), 1…16 | 0 |
| `noteSelfMask` | bool | | on |
| `chokeClass` | int | 0 (none), 1…32 | 0 |
| `chokedBy` | 32-bit set of classes | | empty |
| `chokeFade` | float ms, or *release* | 2…500 | 6 |
| `offsets` | Offsets | | zero |

### Zone

| Field | Type | Range | Default | Unit, note |
|---|---|---|---|---|
| `id`, `groupId`, `sampleId`, `name` | strings | | | |
| `rootKey` | int | 0…127 | 60, or the analysis | |
| `fineTune` | float | −100…+100 | 0 | cents |
| `keyLo`, `keyHi` | int | 0…127, lo ≤ hi | 0, 127 | inclusive |
| `velLo`, `velHi` | int | 1…127, lo ≤ hi | 1, 127 | inclusive |
| `keyFadeIn`, `keyFadeOut` | int | 0…127 | 0 | keys (*Crossfades*) |
| `velFadeIn`, `velFadeOut` | int | 0…127 | 0 | velocity steps |
| `levelDb` | float | −96…+24 | 0 | |
| `pan` | float | −1…+1 | 0 | |
| `keyScaleDbPerOct` | float | −12…+12 | 0 | about `rootKey` |
| `pitchTracking` | float | 0…2 | 1 | semitones per key: 1 follows the keyboard, 0 plays every key at the root pitch (SFZ, SF2, Decent Sampler and Bitwig all have a continuous key track) |
| `reverse` | bool | | off | |
| `oneShot` | bool | | off | note-off ignored; loop ignored |
| `start`, `end` | int64 frames | 0 ≤ start < end ≤ file length | 0, length | at the file's rate |
| `fadeIn`, `fadeOut` | int64 frames | 0…(end − start) | 0 | raised cosine (player) |
| `anchor` | int64 frames | start…end − 1 | start | the frame that lands on the beat under Follow tempo (`../flex/NOTES.md`, M2); not a pre-roll; the plain player ignores it |
| `loopOn` | bool | | off, or the file's loop | |
| `loopMode` | enum | forward, reverse, alternate | forward | |
| `loopStart`, `loopEnd` | int64 frames | start ≤ ls < le ≤ end | the file's, else start, end | |
| `loopCrossfade` | int64 frames | 0…min(le − ls, ls − start) | 0 | |
| `loopCrossfadeShape` | enum | equalGain, equalPower, correlated | equalGain | `../player/NOTES.md`, *Loops* |
| `loopCrossfadeR` | float | −0.5…1 | 1 | the correlation the *correlated* shape is matched to (auto-loop, `../analysis/NOTES.md`) |
| `playToEnd` | bool | | off | on release the voice leaves the loop at its next pass of `loopEnd` |
| `output` | enum | Group (inherit), Main, Out 2…Out 9 | Group | |
| `rrPosition`, `rrLength` | int | 0 (none), 1…16 | 0 | round robin among the zones of one group (*Round robin*) |
| `randomLo`, `randomHi` | float | 0…1, lo < hi | 0, 1 | plays when the note's random draw is in [lo, hi) (*Round robin*) |
| `offsets` | Offsets | | zero | |
| Flex fields | | | | `../flex/NOTES.md` (M2): on, type (Rhythmic, Tonal), Follow tempo, Speed, tempo and its source |

A slice (Quick's Slice mode, *Zone per note*) is a zone: the same `sampleId`, its own `start` and
`end`.

### Offsets (group and zone)

The control bar edits at Instrument, Group or Zone scope (`PLAN.md`, *UI*): the instrument holds the
values, groups and zones hold offsets, added in the value's own unit (**Agate's design**; `PLAN.md`
names offsets for the envelopes and filters on groups; zones get the same set so *Edit at Zone*
means something).

| Offset | Unit | Range | Combines |
|---|---|---|---|
| `cutoff[2]` | st | ±120 | added to the instrument cutoff in st |
| `resonance[2]` | resonance units | ±1 | added, then clamped to 0…1 |
| `drive` | drive units | ±1 | added, clamped 0…1 |
| `envTime[3][delay, attack, hold, decay, release]` | s | ±20 | added, then clamped to the field's range |
| `envSustain[3]` | | ±1 | added, clamped 0…1 |

Time offsets are additive seconds, so a group can give its zones an attack when the instrument has
none (a factor cannot move a time of 0); the matrix's time targets are octaves (*Targets*), and the
two combine as `t = clamp (base + groupOffset + zoneOffset, range) · 2^Σm`.

## Snapshots

How an edit reaches the audio thread (**Agate's design**):

1. The message thread edits the model and builds a new `EngineSnapshot`: groups and zones flattened
   into arrays, every value converted to what the voice needs (gains linear, keys resolved, sample
   pointers), the per-key candidate table (for each key 0…127 the zone indices whose key range
   contains it, in group order), the handle → index maps and the list of key-switch keys. The snapshot
   holds owning references (`std::shared_ptr`) to its `SampleData`; the audio thread only ever reads
   the raw pointers.
2. It publishes the snapshot with `pending.exchange (snapshot)` on a `std::atomic<EngineSnapshot*>`.
   If an older one was still pending, the exchange hands it back and the message thread deletes it
   (the audio thread never saw it). The latest edit wins.
3. At the start of each block, before any event, the audio thread takes `pending.exchange
   (nullptr)`. If it got one, it remaps every active voice by its zone's handle (*Edits during
   playback*), makes it current, and keeps the old one in a **draining list** (fixed capacity 8)
   until no voice refers to it, then pushes it on the **release queue** (`../stream/NOTES.md`,
   *Release queue*). The message thread drains that queue on a 50 ms timer (offline, the render
   thread settling the instrument does, `../../plugin/NOTES.md`) and deletes there,
   after one `StreamPort::syncWithLoader()`, dropping the `SampleData` references with it; the
   ring pool lives on in the newer snapshots that share it (`../stream/NOTES.md`, *Rings*).
4. If the draining list is full, the audio thread leaves the pending snapshot where it is and tries
   again next block; it never waits, and nothing is lost (the pending one is the latest).

Swaps happen only at block starts, so an edit lands up to one block late. Edits are not timed events
and Gate 7 runs without them.

### Edits during playback

At a swap each active voice looks its zone's handle up in the new snapshot:

| Case | What the voice does |
|---|---|
| Zone present, same sample file (path and fingerprint) | takes the new zone and group values; gains and pan glide through the voice's gain smoother, filter and pitch values change on the next tick; loop points change at the next loop pass, clamped to the frames resident in the `SampleData` the voice started with (`../player/NOTES.md`). It keeps that `SampleData` pointer and its old snapshot stays draining until the voice ends |
| Zone present, its sample replaced | 6 ms kill fade (*Click-free events*) |
| Zone deleted, or its group deleted or muted | 6 ms kill fade |
| Key or velocity range, rules, crossfade widths changed | nothing: they decide note-ons |

No edit restarts a voice, and no value jumps into the audio path without a smoother or a fade.

## Note-on

### Event order

For each note-on at sample t (**Agate's design**, in this order):

1. **Key switches.** If the key is in the instrument's key-switch range, the last switch and the
   held-switch state are updated and the note plays nothing.
2. **Note state.** The note joins the held-note list (key, channel, note ID, velocity, time); the
   per-note expression state is created (*Expression*).
3. **Voice mode.** Mono and Legato divert here (*Mono, legato, glide*).
4. **Groups.** For each group in order: the group is a candidate when it is not muted (no group
   soloed, or this one soloed), its trigger is *attack*, and every enabled rule passes (*Selection
   rules*; rules combine with AND; OR is two groups).
5. **Round robin** picks among the candidate groups of each chain, and the note's random draw is
   taken (*Round robin*).
6. **Zones.** For each chosen group, each zone in the per-key candidate list of this group whose
   velocity range contains the selection velocity (`round (velocity·127)` clamped to 1…127, plus
   the *Sample select* modulation evaluated at note-on), whose zone round robin picks it and whose
   random range holds the draw, starts a voice. With a crossfade source other
   than velocity, every zone of the key starts regardless of its velocity range (*Crossfades*).
7. **Limits.** Before each voice starts: note polyphony, the group's voice limit, the polyphony cap,
   in that order (*Voices*). Then chokes (*Choke*).
8. **Start.** Each voice computes its first control values at t (off the tick grid, *Event timing*)
   and starts.

### Selection rules

All optional, all combinable (AND), evaluated at the note-on (release groups: at the release).

| Rule | Fields | Passes when |
|---|---|---|
| Key switch | `lo`, `hi` 0…127; `mode` last, down, up, previous | last: the last key-switch key pressed is in [lo, hi] (it latches; saved with the instrument as `keySwitchLatched`; until one is pressed, the saved one, else `keySwitchDefault`). Down: a key in [lo, hi] is held now. Up: none is. Previous: the previous note-on's key is in [lo, hi]. The four are SFZ's `sw_last`, `sw_down`, `sw_up`, `sw_previous` |
| CC range | `cc` 0…127, `lo`, `hi` 0…127; up to 4 per group | the CC's current value (7-bit) is in [lo, hi] |
| Articulation | `lo`, `hi` 0…127 | the note's articulation ID is in [lo, hi]. The ID is the per-note articulation the processor delivers (`../../plugin/NOTES.md`), else the value of `articulationCc` at the note-on, else 0 |
| MIDI channel | `lo`, `hi` 1…16 | the note's channel is in [lo, hi]. With MPE on, a member channel counts as its zone's master channel (1 lower, 16 upper): member channels carry allocation, not meaning (inference) |
| Bend range | `lo`, `hi` −1…+1 | the channel bend (normalised, 14-bit / 8192) is in [lo, hi] |
| Tempo | `lo`, `hi` BPM | the host tempo (120 without one, `../../plugin/NOTES.md` (g)) is in [lo, hi] |
| Round robin | `chain`, `position`, `length`, `mode` cycle or random | *Round robin* |
| Note context | any, legato only, first only | legato: another key is held (keys down, the pedal not counted); first: none is |

### Round robin

**Agate's design**, three mechanisms so that every imported format maps without loss
(`../../formats/NOTES.md`, *Round robin*):

- **Group chains.** A group's `roundRobin` names a chain (an identifier shared by its members) and
  its `position` (1…`length`) in it; several groups may share a position (they play together). For
  a note, the chain counts when at least one of its groups passed every other rule.
  - **Cycle:** a counter per (chain, key) selects position `counter mod length + 1`, then increments.
    Per key, so a kick does not advance the snare's cycle in a kit whose round-robin layers are
    groups across all keys; a chain used as one global cycle is the same chain on one key.
  - **Random without repeat:** a position drawn uniformly in 1…`length`, except the one last drawn
    for that (chain, key) when `length` ≥ 2, from the round-robin generator (*Event timing*).
  - A note-on that reaches no group of a chain does not advance it. The editor writes positions
    1…k when the user makes a chain of k groups.
- **Zone round robin** (`rrPosition`, `rrLength`): the same cycle among the zones of one group that
  cover the note, a counter per (group, key) (SFZ `seq_position` inside one group, Bitwig's
  round-robin zone logic).
- **Random ranges** (`randomLo`, `randomHi`): one uniform draw in [0, 1) per note-on from the
  round-robin generator, shared by every zone of the instrument (SFZ `lorand`, `hirand`).

Counters reset with the engine. An edit keeps the chain counters when the chains are the same (their
names in order, lengths and modes), else resets them; zone counters follow their group by handle,
so inserting or removing another group leaves them in place (*(M1b review)*).

Shortcircuit XT keeps one counter per set and a shuffle (bag) mode besides (**source**,
`group_triggers.h`); the bag is a later option, not v1.

### Crossfades

Zone fade widths with the group's curve (**Agate's design**; SFZ's `xfin`/`xfout` opcodes map onto
them in import). For a coordinate c (the key, or the crossfade value on 0…127), range [lo, hi] and
widths wᵢ, wₒ:

```
fIn  = wᵢ > 0 ? clamp ((c − lo + 1) / (wᵢ + 1), 0, 1) : 1
fOut = wₒ > 0 ? clamp ((hi − c + 1) / (wₒ + 1), 0, 1) : 1
```

Two zones that overlap by n keys, the lower with wₒ = n and the upper with wᵢ = n, get f values that
sum to 1 on every key of the overlap. Each f becomes a gain by the group's curve:

| Curve | g(f) | Pair sums to |
|---|---|---|
| linear gain | f | constant amplitude (coherent layers) |
| equal power | sin (f·π/2) | constant power (uncorrelated layers) |
| linear dB | f = 0 ? 0 : 10^(−60·(1 − f)/20) | neither; a straight line in dB from −60 dB |

The zone's crossfade gain is `g(fInKey)·g(fOutKey)·g(fInVel)·g(fOutVel)`.

- **Crossfade source** (**Agate's design**, `PLAN.md`'s gate 4 names "group crossfade"; this is
  what it can mean as an event): velocity (fixed at the note-on), or a CC or macro, read
  continuously. With a CC or macro, every zone of the key starts whatever its velocity range, its
  gain follows the source through the voice's gain smoother, and a zone at gain 0 still runs and
  counts against the polyphony (SFZ's `xfin_locc` behaves alike). This is how dynamic layers
  morph under the mod wheel.

### Release triggers

A group with `trigger = release` plays on the note's release: when the note's attack voices enter
their release (key up with the pedals up, or the pedal lifting), or at the key-up itself when
`releaseIgnoresSustain` is on (SFZ's `trigger=release_key`). Rules are evaluated then; the key
is the note's key; the velocity is the note-on velocity or the release velocity (`releaseVelocity`).
Its voices get `−releaseDecay · held` dB, `held` the seconds from note-on to the release; at or under
−96 dB no voice starts. Release voices are one-shot: they ignore note-off and play to their end
(**Agate's design**; SFZ's `rt_decay` is the same law in dB/s).

### Voices

The pool holds `polyphony + 32` voices (**Agate's design**; sfizz adds 1.5× + 4 overflow voices,
**source** `Config.h`, `VoiceManager.cpp`). A voice **counts** while it plays or releases; a voice in
a kill fade does not count, so the overflow carries the fades.

- **Note polyphony:** a new voice beyond the group's `notePolyphony` on this key kills (6 ms) the
  oldest voice of that group on that key; with `noteSelfMask` on, only voices whose note-on
  velocity is at most the new one's are candidates, and a quieter new note is still started beside
  them (SFZ's `note_selfmask`; the rule is checked against the opcode's page in M3, **not
  verified** here).
- **Voice limit:** beyond the group's `voiceLimit`, steal within the group.
- **Polyphony cap:** beyond `polyphony` counting voices, steal among all.
- **Stealing order** (`PLAN.md`; **Agate's design** for the exact rule): among the counting voices of
  the scope,
  1. released voices, the quietest first;
  2. else held voices older than 50 ms (the young-voice protection), the quietest first;
  3. else the oldest voice.

  Ties go to the older. "Quietest" is the voice's level estimate at the last tick: ENV 1's value
  times the voice's static gain (no audio measurement, so it is cheap and deterministic). The
  stolen voice gets the 6 ms kill fade.
- **No free voice** (every voice of the pool busy, cap + 32 fades running): the oldest voice in a
  kill fade is cut and reused. This needs 32 voices fading at once and is counted as a forced cut.
  A streaming voice's ring goes back with the cut, so the new voice finds one at once
  (`../stream/NOTES.md`, *Rings*).
- **Per note:** one note-on starts at most `polyphony` voices, however many zones it layers; the
  rest are not started (*(M1b review)*: 10 000 stacked zones cost 5.9 ms in one note-on before).
- **Flex voices** (M2, `../flex/NOTES.md`, *As built in M2*): before the polyphony rule, a Flex note-on
  while `flexPolyphony` Flex voices count steals among the Flex voices (the order above, reason
  `flexLimit`); the polyphony rule keeps the order above and, within a rank (released, held past
  50 ms, the rest), takes a Flex voice first (Settled 41: Flex first across ranks stole a young held
  Flex note before a plain note in its release). The voice takes a
  stretcher slot of its zone's config from the snapshot's pool; when every slot of it serves a fading
  voice, the oldest of those is cut (a forced cut), and if none is fading the voice does not start.
  Without a Flex factory in `EngineParts` (the area tests' parts), a Flex zone plays as a plain one.

sfizz's default stealer is *oldest*; its envelope-and-age stealer (released voices under half the
mean power, voices younger than half the oldest's age protected) is an option (**source**,
`VoiceManager.cpp` line 65, `VoiceStealing.cpp`). Its 6 ms is `Default::offTime`, the release time
of a fast off (**source**, `Defaults.cpp`, `Voice.cpp` `off()`), not a measured figure.
Shortcircuit XT fades a terminated voice over 8 blocks of 16 samples at 48 kHz (2.7 ms), scaled
with the rate (**source**, `voice.h`).

### Choke

**Directional** (**Agate's design**; SFZ `group`/`off_by` and Decent Sampler's muting are
directional: a closed hi-hat stops the open one, not the reverse). A note-on that starts at least
one voice in a group of class c (`chokeClass` ≠ 0) stops every sounding voice, started by an earlier
note-on, of every group whose `chokedBy` contains c; the stopped group's `chokeFade` decides how:
a raised-cosine kill over that many ms, or *release* (the voice enters its release, SFZ's
`off_mode=normal`). A symmetric class (SF2's `exclusiveClass`; an open hi-hat that chokes the last
open hi-hat) is `chokeClass` c with c in its own `chokedBy`. A CLAP `NOTE_CHOKE` kills the
matching voices (wildcards as `events.h`) over 6 ms. CC 120 (all sound off) kills all over 6 ms;
CC 123 (all notes off) releases all held notes.

### Mono, legato, glide

`Polyphony mode` (host parameter): Poly, Mono, Legato (**Agate's design** for the details).

- **Mono:** one note sounds at a time, last-note priority. A new note kills the current note's
  voices (6 ms) and starts its own; envelopes start from zero. Releasing it while older keys are held
  returns to the most recent held key, re-triggered.
- **Legato:** the first note starts normally. A new note while another is held starts nothing: the
  sounding voices glide to the new key, envelopes keep running. If the new key leaves a voice's zone
  key range, that voice is replaced by one on the zone the new key selects: the old one kills over
  6 ms, the new one starts with the old one's envelope stages and levels copied (no re-attack) and
  the 2 ms start ramp. Releasing returns to the most recent held key the same way. A voice is
  replaced from its own group when that group selects a zone on the new key; otherwise a zone of
  another group the key selects takes the hand-over, so a split across groups, or a key switch
  mid-line, never falls silent (*(M1b)*, found by Gate 4's legato row and the review; rejected: the
  group-only rule, which ended the line with silence). A voice no selected zone can take stays on
  the line, gliding, unless another voice now carries the line, when it ends.
- **Glide:** a voice's pitch starts at the previous note's pitch and moves linearly in semitones to
  its own. Time mode: `Glide` seconds for any interval; rate mode: `Glide` seconds per octave; 0…5 s,
  the Glide parameter's range. Mono glides from the last note played (held or not), Legato only
  between overlapping notes. Poly does not glide. The *Glide* target scales the time (result clamped
  to 0…5 s).
- **Pedals:** sustain (CC 64 ≥ 64) defers note-offs until it lifts. Sostenuto (CC 66 ≥ 64) latches
  the keys held when it goes down and defers their note-offs until it lifts; later keys are
  unaffected. Release triggers follow the deferred release. Half-pedal is not in v1.

## The voice

```
player ─ drive (2×, ADAA) ─┬─ filter 1 ─┬─ (serial: filter 2) ─ blend ─ gains ─ pan ─ bus
                           └─ (parallel: filter 2) ──────────────┘
```

A mono sample runs mono through the filters and becomes stereo at the pan. Every stage at its
neutral setting is skipped (drive 0, filter Off).

### Player

`../player/NOTES.md`: it reads the zone's `SampleData` (`../stream/NOTES.md`, *What the player
sees*) at the ratio `2^(pitch/12)·sampleRate/fs` the engine hands it once per tick (linear in ratio
across the tick), with the tier, the loop and the fades. The engine gives it the pitch in semitones:

```
pitch = pitchTracking·(key − root) + fineTune/100 + Tune + bend·bendRange + noteBend + noteTuning
        + glideOffset + Σ matrix(pitch)
```

`noteBend` is the MPE member bend times `mpeBend`, `noteTuning` the CLAP tuning expression.

### Drive

**Agate's design** on the measurement below: one stage before the filters, per voice.

- **Curve:** `y = tanh (d·x) / tanh (d)`, d = 63·u², u the drive amount 0…1 (instrument drive plus
  offsets plus matrix, clamped). Small signals gain `d/tanh(d)` (+0 dB as d → 0, about +36 dB at
  d = 63); full scale stays full scale; as d → 0 the curve tends to x, so the knob is continuous
  with Off. u = 0 skips the stage.
- **Antialiasing:** 2× oversampling with `myzel::dsp::Oversampler2x` (`common/dsp/Oversampler2x.h`,
  polyphase IIR half-bands) around a first-order ADAA tanh: with `G(x) = log cosh (d·x) / (d·tanh d)`,
  `y[n] = (G(x[n]) − G(x[n−1])) / (x[n] − x[n−1])`, and `tanh (d·(x[n] + x[n−1])/2) / tanh d` when
  |x[n] − x[n−1]| < 10⁻⁵. Double precision; `log cosh u = |u| + log1p (e^(−2|u|)) − log 2`.
- **On and off:** when u crosses 0 on a sounding voice, the bypassed and driven paths crossfade
  over 2 ms, raised cosine (the ADAA's half sample and the half-bands' delay make the two paths
  differ by a few samples at most; for 2 ms that is inaudible, inference).

Measured (simulation): a sine at amplitude 0.5, 65 536 samples, Blackman-Harris window; the largest
spectral line below 20 kHz that is not a harmonic (±8 bins masked), relative to the fundamental. The
2× columns used SciPy's `resample_poly` (a long linear-phase FIR), not M1's IIR half-band; M1's
figures through the built stage are in `voice/NOTES.md`, *Drive*.

| f₀ | drive d (dB) | naive | ADAA1 | 2× naive | 2× + ADAA1 |
|---|---|---|---|---|---|
| 1 kHz | 24 | −57.8 | −63.9 | −122.6 | −118.8 |
| 1 kHz | 36 | −32.1 | −38.1 | −53.3 | −66.0 |
| 2.5 kHz | 12 | −78.8 | −87.7 | −125.4 | −134.3 |
| 2.5 kHz | 24 | −30.3 | −38.5 | −61.1 | −74.4 |
| 2.5 kHz | 36 | −22.9 | −30.9 | −33.0 | −46.1 |
| 5 kHz | 12 | −41.0 | −53.1 | −94.2 | −101.3 |
| 5 kHz | 24 | −19.5 | −29.8 | −37.2 | −56.1 |

ADAA alone gains 6–12 dB; 2× with ADAA gains 20–40 dB over naive at the drives that matter. The
filters after the drive remove some of what remains above the passband, not what folds below it.
Cost is Gate 12's to measure; if 2× does not fit (*Performance*), ADAA alone is the fallback, with
these numbers in the manual.

### Filters

Two filters, each `type`, `cutoffHz` (20…20 000, default 20 000), `resonance` (0…1, default 0),
`keyTrack` (0…2, i.e. 0…200 %, default 0) and `keyCenter` (0…127, default 60). Effective cutoff in
st:

```
cutoff = p(cutoffHz) + group offset + zone offset + keyTrack·(key − keyCenter) + Σ matrix(cutoff)
```

clamped to [p(20 Hz), p(min (20 kHz, 0.45·fs))], converted to Hz once per tick.

| Type | Structure (**Agate's design**) | Resonance → |
|---|---|---|
| Off | skipped | |
| LP 12, HP 12, BP 12 | one `TptSvf` (double): lp, hp, k·bp (unity peak) | Q = 0.7071·(20/0.7071)^r |
| Notch 12 | one `TptSvf`: x − k·bp | Q as above |
| Peak 12 | one `TptSvf`, Simper's bell: x + k·(A² − 1)·bp, Q = 2 | gain 0 … +24 dB, A = 10^(24r/40) (flat at r = 0) |
| LP 24, HP 24 | two `TptSvf` in series: Q 0.5412 and Q₂ (Butterworth at r = 0) | Q₂ = 1.3066·(20/1.3066)^r |
| BP 24, Notch 24 | two identical 12 dB sections | Q as 12 dB |
| Peak 24 | two bells, 12 dB each at r = 1 | |
| Ladder (LP 24) | four TPT one-poles, zero-delay feedback, tanh at the input (below) | k = 4.2r |

**The ladder** (**Agate's design**, derived here; Zavalishin's form, record only). g = tan (π·fc/fs),
G = g/(1 + g), β = 1/(1 + g); one-pole stage i with state sᵢ: `v = (xᵢ − sᵢ)·G; yᵢ = v + sᵢ;
sᵢ ← yᵢ + v`, so `yᵢ = G·xᵢ + β·sᵢ`. Four in series give `y₄ = G⁴·u + S`,
`S = G³β·s₁ + G²β·s₂ + Gβ·s₃ + β·s₄`. With feedback `u = x' − k·y₄` the linear loop solves to
`u = (x' − k·S)/(1 + k·G⁴)`; the ladder takes `u = tanh ((x' − k·S)/(1 + k·G⁴))` (the linear
solution through the saturator: one tanh, no iteration), then runs the four stages on u. x' =
(1 + 0.5·k)·x restores half the bass the resonance takes (a full restore makes the resonant peak
too loud at high k; to confirm by listening in M1). k = 4 is the linear loop's edge, but through
the tanh a ring at k = 4 still decays (slowly), so k = 4.2·r: the ladder sustains from r ≈ 0.95
and the tanh bounds it (measured, `voice/NOTES.md`, *Filters*).

**Routing and blend:** serial `y = (1 − b)·F1(x) + b·F2(F1(x))`; parallel `y = (1 − b)·F1(x) +
b·F2(x)`. Off filters are identity, so the defaults (serial, b = 1, F2 Off) give F1 alone, and both
Off skip the section.

**Updates:** coefficients once per tick (sfizz's `filterControlInterval` is also 16, **source**);
the TPT structures keep their states across coefficient changes. A type change crossfades the old
and the new output over 5 ms, raised cosine, the new filter starting from zero state at the change.

**Response against the analogue prototype.** `PLAN.md` asks for 0.1 dB to 0.4 × Nyquist at zero
drive and resonance. A TPT filter is the bilinear transform of its prototype with the cutoff
prewarped, so it matches exactly at the cutoff and drifts elsewhere by the frequency warping.
Measured (simulation), the exact bilinear responses, |digital − analogue| in dB for
f ≤ 9.6 kHz (0.4 × Nyquist at 48 kHz), counted only where the analogue response is above the floor
named:

| Filter (r = 0) | Floor | fc 100 Hz | 1 kHz | 2 kHz | 4 kHz | 6 kHz | 8 kHz | 12 kHz |
|---|---|---|---|---|---|---|---|---|
| LP 12 | −3 dB | 0.00 | 0.00 | 0.01 | 0.04 | 0.10 | 0.18 | 0.42 |
| LP 12 | −24 dB | 0.00 | 0.37 | 1.57 | 2.07 | 1.42 | 0.57 | 0.42 |
| HP 12 | −3 dB | 0.00 | 0.01 | 0.02 | 0.08 | 0.18 | 0.25 | |
| BP 12 | −3 dB | 0.00 | 0.03 | 0.12 | 0.51 | 0.62 | 0.56 | 1.44 |
| LP 24 | −3 dB | 0.00 | 0.00 | 0.01 | 0.05 | 0.11 | 0.20 | 0.35 |
| LP 24 | −24 dB | 0.00 | 0.15 | 0.60 | 2.56 | 3.14 | 1.38 | 0.35 |
| Ladder, k = 0 | −3 dB | 0.00 | 0.01 | 0.03 | 0.10 | 0.23 | 0.41 | 0.94 |

Down to −60 dB the 12 dB low-pass stays within 0.1 dB only for cutoffs up to 63 Hz, the 24 dB one
up to 255 Hz, the ladder up to 264 Hz. The gate as written cannot pass for a bilinear filter; what
it can test is the passband, and the implementation itself (*Proposed changes to PLAN.md*, 1). An
oversampled or magnitude-matched filter would meet it at a cost per voice the budget does not have.
M1 measured the built filters (`voice/NOTES.md`, *Filters*): the table above holds to 0.01 dB, and
the ladder's passband exceeds 0.1 dB at a 4 kHz cutoff (0.101 dB at 48 kHz, 0.121 dB at 44.1 kHz).

### Envelopes

Three DAHDSR envelopes; ENV 1 is the amplitude. **Agate's design**, exact segment math so M1 tests
against closed forms. State in double, advanced per sample.

| Field | Range | Default ENV 1 | Default ENV 2, 3 |
|---|---|---|---|
| delay | 0…10 s | 0 | 0 |
| attack | 0…20 s | 0 | 0 |
| hold | 0…10 s | 0 | 0 |
| decay | 0…20 s | 500 ms | 500 ms |
| sustain | 0…1 | 1 | 0 |
| release | 0…20 s | 150 ms | 150 ms |
| attackCurve, decayCurve, releaseCurve c | −1…+1 | 0, +1, +1 | 0, +1, +1 |
| velocitySens s | 0…1 | 1 | 0 |

ENV 1's attack, decay, sustain and release **are** the host parameters Amp Attack, Decay, Sustain
and Release, so their ranges and defaults are the frozen parameters' (`../../plugin/NOTES.md`,
*Parameters*); ENV 2 and 3 use the same ranges and defaults so the three read alike.

- **The segment law.** Every timed segment moves from a level a to a level b over T seconds with a
  curve c: κ = c·ln 1001. κ = 0: linear, `L += (b − a)/(T·fs)` per sample. κ ≠ 0: the one-pole
  recursion `L ← G + (L − G)·α`, α = e^(−κ/(T·fs)), target `G = a + (b − a)/(1 − e^(−κ))`, which
  traces `a + (b − a)·(1 − e^(−κu))/(1 − e^(−κ))`, u = t/T, and lands exactly on b at t = T. c > 0
  moves towards b early (fast, then slow), c < 0 the reverse; for κ < 0, α > 1 and the same formula
  holds. The segment ends when L reaches or passes b, set to b; T = 0 jumps to b at the first
  sample. At c = +1 (e^(−κ) = 1/1001) this is exactly the overshoot form
  `b + (a − b)·((1 + r)·e^(−t/τ) − r)`, r = 0.001, τ = T / ln ((1 + r)/r): the gap is −30 dB of its
  start at T/2 and exactly 0 at T, with r/(1 + r) ≈ 0.001 of its starting slope, so there is no
  corner to snap. Decay and release default to it (an exponential that arrives); attack to linear.
- **Delay:** holds the start level for `delay`.
- **Attack** from the start level L₀ (0 at a note-on; the copied level for a legato hand-over) to 1,
  `attackCurve`.
- **Hold** at 1 for `hold`.
- **Decay** from 1 to S, `decayCurve`. S = 1 makes the decay a no-op (L stays exactly 1).
- **Sustain** at S while the gate is on.
- **Release** from the current level L_r, in any stage, to 0, `releaseCurve`: exactly 0 at t = R,
  where the voice ends (ENV 1) or the envelope rests (ENV 2, 3).
- **Velocity:** ENV 1 scales the voice by `velocityCurve(v)^s` (v the note velocity 0…1), with the
  instrument's `velocityCurve`: `square` (v², the default: at s = 1, 40·log10 v dB, the common MIDI
  curve, inference, and SFZ's default `amp_veltrack`), `linear` (v), `sf2Concave` (the SoundFont
  default velocity-to-attenuation modulator, `../../formats/NOTES.md`), or breakpoints (velocity →
  gain, linear between points). ENV 2 and 3 scale their output by `1 − s·(1 − v)`.
- **Time modulation:** delay, attack, hold, decay and release are `clamp (base + offsets, range)`
  times 2^m once per tick (m the matrix sum, octaves; *Offsets*); α, the linear step or the
  segment's remaining time follow without moving L, so a changed time bends the curve without a
  step.
- **ENV 1's floors**: its effective decay and release are at least 2 ms (the parameters may read 0;
  the engine clamps), and its output passes a smoother (two one-poles in series, τ = 0.5 ms each,
  starting at the envelope's first value; one one-pole leaves a corner a release at the sine's peak
  hears, `voice/NOTES.md`, *Envelopes*). They keep its corners off the click gate (*Clicks*). ENV 2 and 3 have no
  floors and no smoother.
- One-shot zones and release voices run their envelopes ungated: the gate never closes, the voice
  ends with its sample.

sfizz's decay and release reach e⁻⁹ (−78 dB) at the set time and are then cut (**source**,
`ADSREnvelope.cpp`); the segment law arrives exactly, which a closed-form test can check.

### LFOs

Four; each `shape`, `rate`, `sync`, `poly`, `delay`, `fade`, `phase`, `randomPhase`. Output in
−1…+1, computed once per tick (**Agate's design**). Shape names as written in the `.agate`: `sine`,
`triangle`, `sawUp`, `sawDown`, `square`, `sampleHold`, `smoothRandom`.

| Shape | Value at phase φ ∈ [0, 1) |
|---|---|
| sine | sin 2πφ |
| triangle | 4·\|((φ + 0.75) mod 1) − 0.5\| − 1 |
| saw up | 2·((φ + 0.5) mod 1) − 1 |
| saw down | −(saw up) |
| square | φ < 0.5 ? 1 : −1 |
| sample and hold | a new uniform value in [−1, 1) each time φ wraps |
| smooth random | cosine interpolation between successive sample-and-hold values |

Every shape but the random ones starts at 0 rising at φ = 0.

- **Rate:** free 0.01…100 Hz (default 5 Hz), or synced: 8 bars … 1/64, straight, dotted, triplet,
  at the host tempo (120 BPM without one). The *LFO rate* target multiplies by 2^m.
- **Poly** (default): one per voice, φ starts at `phase` (0…1 of a cycle, default 0) at the note-on, or at a
  random phase from the voice's draw when `randomPhase` is on. **Mono:** one for the instrument,
  free-running from the engine's reset, or with sync locked to the song position (*Event timing*).
  A mono LFO's rate and depth targets take only global sources (a per-voice source has no single
  value for it; such slots show as inactive).
- **Delay and fade:** each 0…10 s, default 0; the output is 0 for `delay`, then scaled by a linear
  ramp from 0 to 1 over `fade`, counted from the note-on (poly) or from the first note after all
  notes were released (mono). The phase runs from the note-on during the delay.
- **Depth** is 1 unless the *LFO depth* target moves it: `depth = clamp (1 + Σm, 0, 2)`.

### Gains and pan

Per sample, per voice:

```
out = player·(drive, filters) · startRamp · killFade · env1Smoothed · gStatic(L, R)
```

- `gStatic` is computed per tick: zone level, key scaling `keyScaleDbPerOct·(key − root)/12`, group
  level, crossfade gain, release decay, ENV 1's velocity gain, CLAP volume, and the *Level* target
  `clamp (1 + Σm, 0, 4)`; the pan law gives its L and R. Each of gL and gR passes a two-pole
  critically damped smoother (two one-poles in series, τ = 1 ms each), started at its target at the
  note-on (*Clicks*: a full-scale step through it measures −81 dB).
- **Pan:** p = zone pan + group pan + Pan (global) + CLAP pan·2 − 1 + Σ matrix(pan), clamped to
  −1…+1. Law: `gL = cos (π/2·max (p, 0))`, `gR = cos (π/2·max (−p, 0))`: both exactly 1 at the
  centre (Gate 1); the side panned away from falls to −3 dB at |p| = 0.5 and to 0 at |p| = 1, the
  other stays at 1.
  A mono sample is copied to both sides first; a stereo sample is balanced by the same law.

## Mod matrix

24 slots, one matrix for the instrument (Quick uses the first four). Slot fields:

| Field | Type | Default |
|---|---|---|
| `source` | Source (with its CC number) | none |
| `curve` | linear, slowStart, fastStart, switch, or breakpoints | linear |
| `invertSource` | bool | off |
| `via` | Source or none | none |
| `invertVia` | bool | off |
| `amount` | float, in the target's unit | 0 |
| `amountAtViaMin` | float, target's unit | 0 |
| `target` | Target | none |
| `scope` | all voices, or one group | all |
| `bypass` | bool | off |

Contribution of one slot (**Agate's design**, Logic's "amount scaled by a Via range"):

```
s  = curve (source)
s' = invertSource ? (bipolar ? −s : 1 − s) : s
v' = via ? (bipolar(via) ? (v + 1)/2 : v) : 1;  v'' = invertVia ? 1 − v' : v'
m  = (via ? amountAtViaMin + (amount − amountAtViaMin)·v'' : amount) · s'
```

The **curve** shapes the source first: `slowStart` x², `fastStart` 1 − (1 − x)², `switch`
x ≥ 0.5 ? 1 : 0, breakpoints linear between points (x on 0…127 for MIDI sources, as SFZ's
`<curve>`); a bipolar source is shaped on |x| with its sign kept. A slot with a **scope** applies
only to voices of that group (an imported per-group `cutoff_onccN`); a scope whose group is
deleted bypasses the slot. The target's value is its base plus the sum of its slots' m, clamped to
its range. Amounts carry
the target's unit (the UI shows "+24.0 st", "×2", "+0.35"), so 100 % key tracking of a cutoff is
Key → Cutoff, amount +60 st (Key is (key − 60)/60).

**Default slots** (**Agate's design**, so Quick's controls exist without "Add modulation"): 1
ENV 2 → Filter 1 cutoff, 0 st; 2 LFO 1 → Pitch via Mod wheel, 0 st; 3 Velocity → Filter 1 cutoff,
0 st. Amount 0 is silent and does not widen any resident region (`../stream/NOTES.md`).

### Modulation sources

| Source | Range | Scope | Value |
|---|---|---|---|
| Velocity | 0…1 | note | fixed at note-on |
| Release velocity | 0…1 | note | 0 until the note-off, then fixed |
| Key | −1…+1 | note | (key − 60)/60, clamped |
| Random | 0…1 | note | drawn at note-on (*Event timing*) |
| ENV 1, 2, 3 | 0…1 | voice | after velocity scaling; ENV 1 before its smoother |
| LFO 1…4 | −1…+1 | voice (poly) or instrument (mono) | × depth × fade |
| Pitch bend | −1…+1 | instrument | channel bend (MPE: master channel), 14-bit |
| Mod wheel | 0…1 | instrument | CC 1 (with CC 33 as LSB when it arrives) |
| Channel aftertouch | 0…1 | instrument | channel pressure (MPE: master channel) |
| Note pressure | 0…1 | note | the latest of: poly aftertouch on its key, MPE member pressure, CLAP pressure (importers map SFZ `polyaft` here) |
| Note slide | 0…1 | note | MPE member CC 74, or CLAP brightness; starts at 0.5 (inference) |
| Note expression, Note vibrato | 0…1 | note | CLAP expression, vibrato; start at 0 |
| CC n | 0…1 | instrument | any CC 0…127, chosen in the slot |
| Macro 1…8 | 0…1 | instrument; per note with CLAP per-note modulation | host parameters |
| Constant | 1 | | for a Via-scaled offset |

Instrument sources are evaluated once per tick for all voices; note and voice sources per voice.
Smoothing of the incoming values, per tick: CCs, mod wheel and channel aftertouch through a one-pole
of τ = 5 ms, bend 2 ms, note expressions 2 ms (Shortcircuit XT lags note expressions by 64 samples
at 48 kHz, **source** `voice.cpp`), macros 10 ms.

### Targets

| Target | Unit | Amount limit | Range of the result | Rate |
|---|---|---|---|---|
| Pitch | st | ±96 | — | tick; ratio linear per sample |
| Sample select | velocity steps | ±127 | 1…127 | note-on only |
| Sample start | fraction of the reach | ±1 | 0…1 (negative clamps to 0) | note-on only; reach `min (end − start, 20 s)` |
| Loop position | loop lengths | ±1 | inside start…end | tick; applied at the next loop pass |
| Loop length | octaves | ±1 | ×0.5…×2 about loopStart, inside start…end | tick; next loop pass |
| Filter 1, 2 cutoff | st | ±120 | 20 Hz…min (20 kHz, 0.45·fs) | tick |
| Filter 1, 2 resonance | | ±1 | 0…1 | tick |
| Drive | | ±1 | 0…1 | tick |
| Blend | | ±1 | 0…1 | tick |
| Level | gain factor | ±4 | 0…4 | tick, then the gain smoother |
| Volume | dB | ±96 | −96…+24 dB, × the Level factor | tick, then the gain smoother (SFZ `volume_onccN`) |
| Pan | | ±2 | −1…+1 | tick, then the gain smoother |
| LFO 1…4 rate | octaves | ±5 | 0.01…100 Hz | tick |
| LFO 1…4 depth | | ±2 | 0…2 | tick |
| ENV 1…3 delay, attack, hold, decay, release | octaves | ±5 | the field's range | tick |
| ENV 1…3 sustain | | ±1 | 0…1 | tick |
| Glide | octaves | ±5 | 0…5 s | tick |
| Flex speed | octaves | ±2 | the sum clamped to ±2 octaves on the zone's Speed | tick |

41 targets in M1; Flex speed is compiled from M2 (a Flex voice reads it each tick, `../flex/NOTES.md`, *As built in M2*). Each is additive in its unit; the octave targets multiply the base by 2^Σm.
The `.agate` names of sources and targets are `../../formats/NOTES.md`, *Matrix*.
Note-on-only targets read their sources at the note-on (an envelope reads its start level there).

### Global parameters

The host parameters are read once per block, as Basalt's `readSettings()` (one snapshot of the
atomics), and enter at the first tick of the block (**Agate's design**):

| Parameter | Enters as | Smoothing |
|---|---|---|
| Volume | gain on every output bus after the voices (`params::volumeGain`, skipped at exactly 0 dB) | the bus gain smoother, per sample |
| Pan | added to every voice's pan (*Gains and pan*), not a bus balance: a balance after the mix would treat a kit panned per zone differently from the same kit on one stereo file | per tick, through the voice's gain smoother |
| Tune | pitch offset, st | per tick |
| Glide | glide time | per tick |
| Polyphony mode | voice mode, for later notes (a change kills over 6 ms the voices the new mode does not allow) | |
| Macros | sources (plus any CLAP per-note offset, *Expression*) | one-pole 10 ms, per tick; this is the only smoothing a macro gets |
| Filter 1, 2 cutoff and resonance | the instrument values the offsets and the matrix add to | per tick (cutoff in st) |
| Amp attack, decay, sustain, release | ENV 1's fields (*Envelopes*) | per tick |
| Quality tier | the player's tier for later notes (`../player/NOTES.md`); not instrument data | |

This table is the single statement of how the host parameters enter the engine;
`../../plugin/NOTES.md` points here.

## Expression

The engine takes per-note events and does not care which format sent them (the processor maps
formats to events, `../../plugin/NOTES.md`). **Agate's design**:

- **Note identity:** a note is (note ID, channel, key); the note ID is the host's (CLAP) or −1.
  Events address notes by the CLAP wildcard rules (`events.h`, **source**): −1 matches any. A
  note-off with an exact key and channel ends the newest held note there; one with a wildcard ends
  every held note it matches. A held key counts once from its note-on to its note-off or choke; a
  stray note-off changes no count.
- **CLAP note expressions** are statements of value (**source**): the voice keeps the latest of each.
  Tuning (st, ±120) adds to the pitch; volume (0…4, linear) multiplies `gStatic`; pan (0…1) adds
  `2·(pan − 0.5)` to the pan. Pressure, brightness, expression and vibrato are matrix sources.
  An expression at the note-on's sample applies from the first sample (`events.h`).
- **MPE** (inference on the MPE specification, not opened): with `mpe` on, the lower zone's master
  is channel 1 and its members 2…n, the upper zone's master 16; member-channel pitch bend × `mpeBend`
  is `noteBend`, member channel pressure is Note pressure, member CC 74 is Note slide; master-channel
  messages are the instrument's. The zone layout comes from the instrument, or from the MPE
  configuration message when the processor passes it on. A layout change re-reads every held
  note's channel: a note whose channel stops being a member takes the channel's bend from then on.
- **Without MPE:** poly aftertouch is Note pressure for its key; everything else is per channel and
  the engine is omni (every channel plays; the *MIDI channel* rule filters groups).
- **Bend range:** `bendUp`, `bendDown` 0…96 st; `mpeBend` 0…96, default 48.
- **CC 7, 10, 11** with `volumeCcs` on: CC 7 and 11 scale every bus by `40·log10 (v/127)` dB each
  (the common MIDI volume curve, inference), through the bus gain smoother; CC 10 adds
  `(v − 64)/63.5` (clamped to ±1) to every voice's pan, like the Pan parameter. Off, they are plain
  CCs.
- **Per-note macro modulation** (CLAP parameter modulation with a note ID): a per-voice offset added
  to the macro before clamping to 0…1.
- **Voice end:** the engine reports a note's end (note ID, channel, key) so the processor can send
  CLAP `NOTE_END`: a note ends when its last voice has ended and its gate has closed (key up and
  pedals up), since a release trigger may still start a voice. A note that started nothing (a
  key-switch key, a key no zone plays) ends at its note-off; a choked note ends when its voices do.

## Event timing

**Agate's design**; this section is what Gate 7 (block-size determinism) rests on.

- **Absolute time.** The engine counts samples from its last `reset()` in an `int64`. Tick k covers
  [16k, 16k + 16). Every control-rate update (sources, matrix, filter coefficients, envelope time
  coefficients, LFOs, gStatic targets, the pitch ratio) happens at tick starts on this grid, never
  relative to the block start.
- **Block splitting.** A block is split at every event and every tick start. All voices render up to
  an event's sample before the event is applied. Events at the same sample apply in list order.
- **Off-grid starts.** A voice starting at sample t computes its first control values at t from the
  sources' values at the last tick, and joins the grid at the next tick. Per-sample ramps (the pitch
  ratio, the gain smoothers) run from tick to tick.
- **Control-rate events** (CC, bend, pressure, expressions, pedals' effect on sources) update their
  smoother's target at once; the smoother advances at ticks. Note events (on, off, choke, pedals'
  effect on note-offs) act at their sample.
- **Random.** Two xorshift32 generators (`myzel::dsp::Rng`), seeded from `seed` at `reset()`: one for
  the per-note draws (Random source, random phase, sample-and-hold seeds; one draw per voice at its
  start, in event order), one for round robin. Adding a random slot never changes a round-robin
  sequence.
- **Tempo.** Synced LFOs derive their phase from an integer sample count since an anchor:
  `φ = φ_anchor + (t − t_anchor)·inc`. The anchor is re-taken from the host's song position only when
  the transport starts, jumps (the position differs from the prediction by more than 16 samples, as
  sfizz's `playheadMovedFrames`, **source**) or the tempo changes; a steady transport never re-reads
  it, so block boundaries leave no rounding trace.
- **No per-block state** in the audio path: nothing accumulates per block (stealing level estimates
  are per tick), and no loop has a vectorised body with a scalar remainder whose rounding depends on
  where a segment ends: vectorise across voices or channels, never across time inside a segment, or
  use the same arithmetic in both paths. The build already turns FMA contraction off
  (`-ffp-contract=off`, root `CMakeLists.txt`).
- **Streaming** is deterministic while no voice underruns: the data are the same whenever they
  arrive. Gate 7 renders with an instant in-memory reader and requires zero underruns.
- **Denormals:** `juce::ScopedNoDenormals` per block, as the siblings; the same for every block size.

What makes renders differ, then, is only what Gate 7 excludes: edits (snapshot swaps at block
starts), host parameter changes (read per block) and underruns.

## Click-free events (Gate 4)

### The measurement

The tools lane's click metric (the gate kit's `clickCrestDb`, `common/testing/Signals.h`, **source**;
Halite's before #67), on a signal it can read:

- **Material:** a 10 s mono 48 kHz sample of a 220 Hz sine at amplitude 0.5 (−6 dBFS), root key 57
  (A3), played at its root, filters off. Its own third difference sits at −89.4 dB of its RMS
  (measured, simulation), 29 dB under the gate.
- **Metric:** `crest = 20·log10 (max |y[n] − 3y[n−1] + 3y[n−2] − y[n−3]| / RMS)` over
  [event − 5 ms, event + fade + 50 ms], RMS = 0.5/√2 (the steady state), each output channel, the
  worst reported.
- **Gate:** crest ≤ −60 dB for every event below at 44.1, 48 and 96 kHz and block sizes 1, 64, 512.
  Note-on cases start at a frame where the sine is at its peak (the worst start).

Why not a high-pass energy measure: a 4th-order Butterworth high-pass at 2 kHz leaks the 220 Hz sine
at −74.6 dB and reads a 6 ms raised-cosine fade at −72.0 dB, a hard cut at −35.6 dB (measured,
simulation): the third difference separates the cases by more (−87.7 vs −27.8 dB) and is the
family's metric. At 1 kHz both metrics drown in the sine itself (−50.0 dB and −24.2 dB steady), so
the material stays a low sine.

Reference figures (measured, simulation, 220 Hz, the metric above; the steady sine, the hard cut and
the 2 and 6 ms raised-cosine fades are the kit's known answers, `[gatekit]` in
`plugins/galena/tests/GateKitTests.cpp`):

| Event shape | crest |
|---|---|
| steady sine, no event | −89.4 dB |
| hard cut | −27.8 dB |
| linear fade 6 ms | −46.9 dB (fails: the ramp's corners) |
| raised-cosine fade 0.5, 1, 2, 3, 6, 10 ms | −48.6, −56.6, −74.5, −77.1, −87.7, −88.8 dB |
| start at the sine's peak, raised-cosine ramp 0, 32, 64, 96, 128 samples | +9.0, −49.4, −61.4, −68.4, −73.4 dB |
| instant release through a one-pole 0.5 ms | −49.7 dB (fails) |
| exponential release (overshoot form) 2, 6, 10 ms, no smoother | −50.9, −60.0, −64.2 dB |
| the same through a one-pole 0.5 ms | −69.0, −76.7, −79.8 dB |
| linear attack 1, 2 ms through a one-pole 0.5 ms | −58.0, −74.1 dB |
| full-scale gain step through the two-pole smoother, τ = 1, 2 ms | −81.4, −86.6 dB |
| full-scale step on the tick grid (linear per sample) only | −23.0 dB (fails) |
| the same, then the two-pole 1 ms | −84.5 dB |
| CC 0 → 127 in 7-bit steps over 250 ms, equal-power crossfade 220 Hz → 330 Hz, no smoother / two-pole 1 ms | −56.5 / −78.5 dB (330 Hz steady −78.9) |

So every fade is a raised cosine (a linear fade's corners fail at any useful length), a start needs
at least 2 ms, ENV 1 needs its 2 ms floors and its smoother, and every gain that follows a
control value needs the two-pole smoother. The −69.0 dB of the 2 ms release through a one-pole was
at a benign phase: a release at the sine's peak measures −46.5 dB (44.1 kHz), and through two
one-poles of 0.5 ms −73.3 dB (measured, simulation; the built voice, `voice/NOTES.md`).

### The events

| Event | What the engine does | Fade |
|---|---|---|
| Note-on at the file's first frame, forward | nothing: the file's own onset (Gate 1 depends on it) | — |
| Note-on anywhere else (start offset, *Sample start*, reverse, a slice, a legato hand-over) | start ramp | raised cosine, 2 ms; a zone's `fadeIn` applies on top, by position from the zone's start |
| Release (note-off, pedal up, CC 123) | ENV 1's release through its smoother | release ≥ 2 ms |
| Steal (cap, voice limit, note polyphony) | kill fade | 6 ms raised cosine |
| Choke | kill fade, or the stopped voice's release | `chokeFade` (2…500 ms, default 6), or *release* |
| CLAP note choke, CC 120 | kill fade | 6 ms |
| Mono re-trigger | old voices kill; new voices start by the note-on rules | 6 ms; start rules |
| Legato hand-over to another zone | old kills; new starts with copied envelopes | 6 ms; 2 ms ramp |
| Round-robin change | the new voice starts by the note-on rules; the previous one plays on (or is killed by `notePolyphony`) | start rules; 6 ms |
| Group crossfade by CC or macro | crossfade gain through the gain smoother | two-pole, 1 ms |
| Mute, solo, zone or sample deleted or replaced | kill fade | 6 ms |
| Zone and group value edits | gain smoother, per-tick filter and pitch values | |
| Underrun | the voice fades out before its data run out (`../stream/NOTES.md`) | 2 ms raised cosine |
| Filter type change | old and new outputs crossfade | 5 ms raised cosine |
| Drive on or off | bypassed and driven paths crossfade | 2 ms raised cosine |
| Loop points, loop on or off | `../player/NOTES.md` | |
| Polyphony mode change | voices the new mode does not allow kill | 6 ms |

The first ten rows are gated: `PLAN.md`'s seven events (note-on at a non-zero start, release, steal,
choke, mono re-trigger, round-robin change, group crossfade) and the CLAP choke and legato hand-over,
which use the same fades. The rest are reported in the same table.

## Outputs

- Each voice sums into one stereo bus: the zone's `output`, or its group's when the zone says
  Group. Buses: Main and Out 2…Out 9 (`PLAN.md`, *Plugin metadata*: eight stereo auxiliaries, off
  by default).
- The processor hands the engine nine channel-pointer pairs; a disabled bus is a null pair, and a
  voice routed to it goes to Main (**Agate's design**, `PLAN.md`). The fallback is resolved per
  block, so enabling a bus in the host moves sounding voices to it at the next block, with no fade:
  the host reconfigures buses only between `prepareToPlay` calls in practice (inference; the
  processor test checks a layout change mid-note).
- Volume and CC 7, 11 apply to every bus after the voices, through the bus gain smoother; at their
  neutral values the multiply is skipped. Pan and CC 10 enter each voice's pan (*Gains and pan*).
- The preview voice (`PLAN.md`, *Browser*, M3) is outside the pool and always plays through Main:
  `Preview.{h,cpp}` beside the engine, mixed by the processor after the engine's block, at the
  browser's preview level, never on an auxiliary bus (`../../formats/NOTES.md`, *Browser back end*).

## Performance

`PLAN.md`'s budget: a Standard voice with two filters and three envelopes ≤ 0.1 % of a core at
48 kHz. The voice's control work per tick (24 slots, 4 LFOs, coefficient updates for two filters)
is amortised over 16 samples; the per-sample work is the player, up to two filters (four SVF
sections or the ladder), ENV 1 and its smoother, two two-pole gain smoothers and the bus sums. Drive
adds the 2× half-bands and two ADAA evaluations per host sample when it is on; Gate 12 reports it on
its own row. The budget is gated through the engine (Gate 12, *Measured in M1b*): in M1 the voice
cost 109–113 cycles at r 0.5 and 1.02, over the 0.1 % budget (97.9), and 197–199 at r = 2 (≤ 195.8).
*(M2)* Exact savings in the engine and the voice (*Measured in M2*) bring it to 97.9 / 99.0 / 185.2
and 64 voices to 6.30 % (interleaved runs, load average 6, void by the rule): r 1.02 still misses
by about 1 %. The `[.perf]` rows in `voice/NOTES.md`, *Cost*, are components for tuning (player 23 +
voice DSP 64 = 87 at r ≤ rx): they leave out the engine's own per-voice work, about 24 cycles for
this voice in M1, about 12 since M2.

*(M2)* **The engine's tick skips what did not change** (exact: a skipped step would have left its
state as it was, to the bit):

- The 128 CC smoothers approach their targets only while one of them differs from its target
  (`memcmp` of the two arrays); `approach()` returns at once for a value already at its target to
  the bit. They were most of the engine's fixed cost: the engine with no voice went from 41 to 25.6
  cycles per sample.
- `controlFor()` (a voice's base controls: the zone's and the group's settings, the block's cutoff,
  resonance and amp ADSR parameters, the tempo) runs again only when its inputs moved: a
  `controlEpoch` advances with each new snapshot and each block whose `ControlParameters` (compared
  bitwise) differ from the last; a slot keeps the epoch, zone and key its control was made from.
- The ratio's `exp2` runs only for a new pitch (compared bitwise) or a new file; a launch clears
  the cache.

## Gates

What each `PLAN.md` gate checks in this area (the player's and the stream's rows are in their
NOTES).

| Gate | Engine check |
|---|---|
| 1 Identity | One zone at its root, filters Off, drive 0, ENV 1 attack 0 and sustain 1, velocity 127 (or velocity sensitivity 0), level and pan 0, Volume 0 dB, no slot with a non-zero amount, file rate = host rate (44.1, 48, 96 kHz), the note held past the file's end: every output sample equals the file's decoded float sample to the bit, and every sample after the end is exactly 0. Mono and stereo files; 16-bit, 24-bit and 32-bit float WAV; block sizes 1, 7, 64, 512 and seeded random sizes; resident and streaming (head shorter than the file); Main and Out 2 (and Out 2 disabled: Main). every tier (each reads plane E at r = 1, `../stream/NOTES.md`, *Load*: the copied phase) |
| 4 Clicks | *Click-free events*: every row at 44.1, 48, 96 kHz and blocks 1, 64, 512, crest ≤ −60 dB; the first ten rows gated, the rest reported |
| 5 Loop seams | the player's two criteria (`../player/NOTES.md`, *Gates*: the periodic-material reference, and the seam metrics for real loops), run through the engine on the committed `vsco-*` sustained excerpts with a pitch LFO (±1 st, 5 Hz), loop position and length modulated, and at ratios 0.5…4 |
| 7 Determinism | a fixed event script (below) rendered at block sizes 1, 7, 64, 512 and seeded random sizes: all 18 output channels identical to the bit; zero underruns; goldens per tier (0.75 s of Main, float32, re-recorded only for an intended sound change, as Basalt's) |
| 12 Perf | cost per voice per tier at ratios 0.5, 1 (the copy path, reported), 1.02, 2, 4: player only; with two LP 24 filters and three envelopes and four LFOs and eight slots; with drive; the ladder; 64 voices at once. Gated: the budget voice at Standard (0.1 % at r 0.5 and 1.02, 0.2 % at 2, 0.35 % at 4) and 64 voices. `--cpu 4` pins the measuring thread alone; a run with the 1-minute load average above 2 is void |
| Filters (`PLAN.md`, *Engine*) | *Proposed changes*, 1 |
| Real time | no allocation, lock, I/O or system call in `process()` (`common/testing/Allocations.h`; RealtimeSanitizer where the compiler has it, `../stream/NOTES.md`) |

**Gate 7's event script** (generated with a fixed seed, committed as a test fixture): 20 s; 400
notes over keys 24…108 and velocities 1…127 with overlaps; CC 1, 7, 11, 64, 66, 74 sweeps; pitch
bend; poly and channel aftertouch; MPE on a second pass; a key switch every 2 s; two round-robin
sets (cycle, random); a choke pair; release triggers; Mono and Legato sections with glide; an
instrument using every source and every target once, two filters (an SVF and the ladder), drive,
three envelopes, four LFOs (two synced to a steady 120 BPM transport), CC crossfade between two
layers, samples resident and streaming. *(M1b)* As built (`tests/support/GateDeterminism.cpp`):
generated in code from a fixed seed rather than committed, run through the processor on all nine
buses; the 41 targets need two instruments of 24 slots (variants A and B); four passes (Poly, MPE,
Mono with glide, Legato with glide), the Poly Mode parameter static within a render, since a change
lands on a block boundary and block plans differ. The script draws with libstdc++'s uniform
distributions written out in the test: the standard leaves their algorithms to the library, and
libc++ drew another script from the same seed (macOS CI missed every golden by +4 dB).

### Measured in M1b (2026-12-03, `AgateMeasure`)

Release build, this machine (i9-12900K, shared with other sessions, load average 2.7–5). Full grids
unless marked.

- **Gate 1: passes.** 1 242 rows bit-exact (sign included): engine at 44.1/48/96 kHz, 16/24/32f
  files mono and stereo, every tier, resident and streaming (H 4 096), blocks 1, 7, 64, 512 and
  random, Main, Out 2 and Out 2 disabled; the processor at the real-time tiers resident and paced
  streaming, Render offline streaming. A file's −0.0 and a denormal come out unchanged.
- **Gate 4: passes.** 126 gated rows at 44.1/48/96 kHz × blocks 1, 64, 512. Worst per event (44.1 kHz,
  where the steady sine's own crest is −87.2 dB): note-on, steal, choke, mono re-trigger, legato
  hand-over and both round-robin rows −66.9 dB (the 2 ms start ramp); release 0 at a peak −73.5;
  release 150 ms −87.0; CLAP note choke and CC 120 −85.8; group crossfade −76.7. Each row also checks
  the observer saw the kill it expects and that the new voice sounds on its bus at 0 dB ± 0.5.
  Reported: underrun −70.4, mute and zone deletion −83.0, level −12 dB −65.6, filter switched on
  −58.0 (44.1 kHz, block 1; −61.9 at block 64), drive 0 → 0.3 −46.9 (the driven sine's own crest is
  −47.6 dB: the drive's harmonics, not the switch), loop on −87.2, Poly → Mono −83.0. Flex Speed: a
  jump from ½× to 2× in M2, `AgateMeasure flex` (`../flex/MEASURED.md`).
- **Gate 4 found a bug, fixed:** in Legato, a held line whose next key is played only by another
  group fell silent (the replacement searched the victim's own group only); *Mono, legato, glide*.
- **Gate 5:** `../player/NOTES.md`, *Gates*.
- **Gate 6:** `../stream/NOTES.md`, *Gate 6 through the engine*.
- **Gate 7: passes.** 164 rows: blocks 1, 7, 64 and random identical to block 512 on all 18
  channels, every tier, both variants, all four passes, 0 underruns, every channel sounding
  (−12.6 / −13.5 dB mean); the four goldens recorded once (`tests/golden/`, 2026-12-03) and matched
  to the bit.
- **Gate 12: fails** (the least of five runs of 1 s, eight voices, engine with no voice subtracted;
  that engine costs 41 cycles per sample on its own). Per voice, in cycles per output sample (0.1 %
  of a 4.7 GHz core is 98). First run `taskset -c 4` (a P-core, load average 2.7–5); re-run after
  the review with `--cpu 4` (the measuring thread alone on core 4) and the gated r 1.02: load average
  4.3, **void by the load rule**, figures within 2 % of the first:

  | Voice | Tier | r 0.5 | r 1 (copy) | r 1.02 (review) | r 2 | r 4 |
  |---|---|---|---|---|---|---|
  | player only (filters off, drive 0) | Draft | 42.9 | 36.9 | 43.7 | 42.9 | 42.8 |
  | | Standard | 57.0 | 37.3 | 58.1 | 147.2 | 230.8 |
  | | High | 57.0 | 37.2 | 58.1 | 329.2 | 590.3 |
  | | Render | 56.9 | 37.2 | 58.2 | 417.9 | 766.1 |
  | **budget: two LP 24, three envelopes** | Draft | 95.3 | 88.3 | 96.9 | 94.9 | 95.1 |
  | | **Standard (gated)** | **109.7** (≤ 97.9; review 111.2) | 88.7 | **113.3** (≤ 97.9) | **197.2** (≤ 195.8; review 199.2) | 282.9 (≤ 342.6) |
  | | High | 109.7 | 88.7 | 111.9 | 381.5 | 643.5 |
  | | Render | 109.8 | 88.9 | 112.1 | 471.3 | 815.5 |
  | budget, four LFOs and eight slots | Standard | 143.6 | 145.9 | 146.3 | 228.0 | 310.5 |
  | budget, drive 0.3 | Standard | 446.7 | 421.8 | 444.8 | 530.3 | 616.0 |
  | ladder and LP 24 | Standard | 267.2 | 249.7 | 271.6 | 357.1 | 442.9 |

  64 budget voices at r 0.5, Standard: 6 736 cycles per sample, **6.88 % of a core** (≤ 6.4 %;
  review 6.93 %; Draft 6.03 %, High 6.87 %, Render 6.88 %). The budget voice misses at r 0.5 and
  1.02 by 12–16 % and at r 2 by 1–2 %. Through the engine a voice with filters off already costs 37
  cycles at r = 1, against 5.3 + 17.6 for the player and the neutral voice DSP benched alone: the
  engine spends about 14 cycles per voice on its own (tick, telemetry, bus sums), about 24 for the
  budget voice. Not profiled further in M1; the voice DSP is `voice/`'s, the figures are reported,
  not tuned here. The disk row (unpinned since the review): 0 underruns, loader 35 % of a core,
  worst time to empty 0.247 s.

### Measured in M2 (2026-12-18, perf agent, issue #5)

Gate 12's rows judged by interleaved A/B runs: the old and the new `AgateMeasure` alternating,
`perf --quick --cpu 4 --seconds 0.1`, the least of each row over N rounds (each round itself the
least of three runs). Every load average was above 2, so **every figure is void by the rule**; the
verify run takes the gated figure on a quiet machine. Cycles per voice per sample, Standard, the
budget voice (two LP 24, three envelopes); 64 voices in % of a core:

| Step | Rounds, load average | r 0.5 | r 1 (copy) | r 1.02 | r 2 | r 4 | 64 voices | Engine with no voice |
|---|---|---|---|---|---|---|---|---|
| M1 base → the engine's tick (CC skip, control epoch, ratio cache) | 8, 3.9–4.5 | 110.5 → 101.3 | 89.3 → 82.4 | 109.1 → 101.2 | 196.7 → 187.6 | 281.2 → 271.7 | 6.91 → 6.35 | 41.2 → 25.6 |
| → the voice's tick, first part (`voice/NOTES.md`, *Cost*) | 8, 6.1–6.5 | 100.9 → 97.7 | 82.6 → 79.6 | 100.3 → 99.9 | 186.6 → 185.5 | 271.0 → 270.1 | 6.35 → 6.29 | 25.2 → 25.4 |
| → envelope inputs compared in place, the history copy | 8, 6.4–6.7 | 98.9 → 97.3 | 80.2 → 79.9 | 99.5 → 99.4 | 185.1 → 184.3 | 270.0 → 268.6 | 6.29 → 6.24 | 25.1 → 25.0 |
| → the filters read and write floats | 12, 5.2–5.7 | 97.7 → 97.6 | 79.8 → 79.0 | 99.6 → 98.7 | 185.1 → 185.0 | 269.1 → 268.3 | 6.26 → 6.27 | 25.5 → 25.7 |
| **M1 base → M2, end to end** | 10, 6.0–6.5 | **106.8 → 97.9** | 90.7 → 79.3 | **111.2 → 99.0** | **196.9 → 185.2** | 281.7 → 268.2 | **6.94 → 6.30** (6 795 → 6 171 cycles) | 41.3 → 25.6 |

Budgets: 97.9 at r 0.5 and 1.02, 195.8 at r 2, 342.6 at r 4, 6.4 % for 64 voices. Against them,
void: r 0.5 at the line, r 1.02 about 1 % over, the rest pass. The rows between steps differ by a
cycle or two from run to run (code layout, the hyperthread sibling of core 4 was not reserved): the
end-to-end row is the one to quote. In that run the medians were about 70 % above the least.

Every step is sound-identical: the voice's 696-render battery bit-exact after each; at the end
`AgateMeasure all` on the full grids (identity, aliasing, passband, clicks, seams, determinism)
returned all 2 068 rows with the same measured values and notes as the M1 base (seams' 12 known
failures included, #4), the goldens matched (−339 dB, identical) and the 44 click renders
(`clicks --quick --dump`) byte-identical.

Where the rest goes (callgrind, the gate's rows): the player about 42 % of the instructions (the
2× path's kernel, `../player/`), the voice's render about 28 % (the four SVF sections 19 %, the
conversions, the gains), the engine's tick about 28 % (the voice's tick 19 %: the filters'
coefficients for a modulated cutoff, one `tan` and one `exp2` per filter per tick, about 4 %; the
matrix, the envelopes' `advance`, the LFOs). Further cuts that keep the bits are small; the
`tan` and `exp2` by tables, or a cheaper LFO sine, would change the sound (`voice/NOTES.md`, *Cost*).

### Measured in M5 (2026-12-19, gates step, issue #5)

The two cuts are the player's (`../player/NOTES.md`, *M5 status*: both channels' sums at once,
`toPos` without `llround`). **The gated run passes**: `AgateMeasure perf --cpu 4` at a load average
of **1.49** (valid; `powersave` governor, core 4), 7 pass, 0 fail:

| Row | Measured | Budget |
|---|---|---|
| Standard, r 0.5 | 96.64 | 97.9 |
| Standard, r 1.02 | 97.04 | 97.9 |
| Standard, r 2 | 187.37 | 195.8 |
| Standard, r 4 | 271.79 | 342.6 |
| 64 voices at r 0.5 | 6.227 % (6 097 cycles) | 6.4 % |
| r 1 (copy path), reported | 79.60 | |

The 64 voices streaming from disk: 0 underruns, loader 21.6 % of a core.

Interleaved A/B, the M4 base against the final binary (`ab.py`, 8 rounds, load average 1.53–2.14),
least / median of the rounds:

| Row | Base | Final |
|---|---|---|
| r 0.5 | 98.77 / 99.16 | 96.81 / 97.08 |
| r 1 (copy) | 79.13 / 79.87 | 79.84 / 80.12 |
| r 1.02 | 99.70 / 100.35 | 97.46 / 97.54 |
| r 2 | 183.67 / 185.54 | 186.60 / 187.73 |
| r 4 | 268.57 / 270.18 | 271.21 / 271.87 |
| 64 voices | 6.42 % / 6.43 % | 6.22 % / 6.23 % |
| Engine with no voice | 25.70 / 26.20 | 25.40 / 26.05 |

About 2 % off the 2× path and 3 % off 64 voices; r 2 and r 4 (the scaled read) come out 1–1.5 %
higher, within what code layout moved between steps in M2, and inside their budgets by 4 % and
21 %. An earlier A/B at a load of about 10 (void) had r 2 and r 4 lower by 1.5–2 %. r 1.02 keeps
0.9 % of margin: a machine or compiler change can take it back.

Sound-identical: the voice battery against the base build's reference file (`AGATE_VOICE_REFERENCE`,
compare), and `AgateMeasure identity aliasing passband clicks seams flex determinism` on the full
grids returned all 2 261 rows with the base's values (seams' 4 and flex's 4 known failures
included), the goldens −338.987 dB as before, the 44 click dumps and Gate 8's 189 dumps
byte-identical.

## Implementation

Engine control as built in M1 part a (`Engine.cpp`, `SnapshotBuild.cpp`, `Selection.h`, `Mpe.h`,
`MidiDecoder.h`), tested in `tests/engine/` against doubles (`EngineRig.h`). **Agate's design**
throughout, each with the alternative not taken.

- **The observer.** `Engine::setObserver` takes an `EngineObserver` that receives a `VoiceEvent`
  (start, release, kill, legato hand-over, end; the reason; slot, group, zone, absolute sample, fade
  length) for every decision, on the audio thread. The tests compare these logs across block sizes;
  the processor passes none. Rejected: comparing audio only, which cannot tell a wrong voice from a
  right one with the same sum.
- **MIDI decoding.** `MidiDecoder` turns MIDI 1.0 channel messages into `Event`s for every format's
  MIDI path; it tracks the RPN selection per channel and adds an `mpeLayout` event for RPN 6 on
  channel 1 (lower) or 16 (upper). An NRPN deselects. JUCE's `MPEInstrument` is not used (it locks
  and allocates, `../../plugin/NOTES.md`, (b)).
- **MPE layout.** `both` splits the fourteen member channels evenly: lower members 2…8, upper 9…15.
  A configuration message switches MPE on for the session, sets the member bend range to 48, and
  survives new snapshots and `reset` (the controller sent it once; a transport stop must not undo
  it). RPN 0 on any member channel sets one member bend range for the session (overriding
  `mpeBend`); RPN 0 on a master channel is not handled. A member channel
  counts as its zone's master for the *MIDI channel* rule.
- **Settings across swaps.** A voice keeps a pointer to the snapshot its settings (voice settings,
  matrix) come from: the one it started under, or the last one it was remapped to. A kept voice is
  remapped (`VoiceProcessor::remap`) at the swap; a snapshot is released only when no voice starts
  from it or reads its settings. Rejected: remapping only at start, which leaves a level edit
  unheard until the next note.
- **Expressions at the note-on's sample.** A CLAP expression, per-note macro or poly pressure for a
  note at the sample of its note-on re-launches the note's voices at that sample (start values,
  player parameters and gains computed again, nothing rendered yet), so the value applies from the
  first sample. Rejected: the 2 ms glide from the default, which plays a pitch slide for an
  at-start tuning.
- **Glide** runs in keys (double), scaled by the zone's pitch tracking, and steps once per tick; its
  last step lands on the tick nearest its time, so rounding never adds a tick.
- **Samples still loading** resolve to silent zones; the store's `onReady` rebuilds the snapshot.
  The loader writes `frames` before `ready`, so reading the region earlier would race.
- **Crossfade from a CC or macro** uses `max (1, v)` as the coordinate (velocity's range is 1…127),
  so CC 0 sounds the bottom layer instead of nothing.
- **Note polyphony** counts the group's voices on the key that belong to other notes (a layered
  note never masks itself) and kills one candidate, the oldest. Rejected: killing every excess
  voice, which cuts more than one voice for one new note.
- **CC 123 to 127** (all notes off and the mode messages) release every held note regardless of the
  pedals; CC 120 kills every voice over 6 ms; CC 121 resets the controllers (RP-015).
- **Articulation** comes only from the articulation CC; there is no per-note articulation event in
  v1.
- **Note end** for a note that started no voice is reported at its note-off; for others, on the
  tick where its last voice ends. *(M1b review)* A key-switch key's note-on is a note too (flagged,
  it plays nothing and holds no key in the selection rules' counts), so a CLAP host gets its
  `NOTE_END`; before, a key switch's note ID never ended.
- **Held-key counts** *(M1b review)*: a note lowers its key's count once, at its note-off, its
  choke (CLAP sends no note-off after one) or its steal from the note table, so *first only* and
  *legato only* never see a key held that is not; a stray note-off finds no note and counts
  nothing. A note-off with key and channel −1 matched no note before (the wildcard was clamped).
- **Stealing level** is `amplitudeEnvelope × static gain without velocity`; the voice's envelope
  value already carries the velocity gain.
- **Snapshot hand-off.** The draining list holds 8 retired snapshots; a ninth swap waits until one
  frees. Retired snapshots go to the message thread through a 64-entry FIFO and `collectGarbage`.
  A swap that changes the round-robin chains (names, lengths, modes: *(M1b review)* the signature
  hashed only the names) resets their counters; zone counters move to their group's new index by
  handle, without allocating (a spare table swapped in). A key-switch range edit resets the latched
  switch to the new default; other edits keep both.
- **The CCs a load starts from** *(M3)*. A snapshot carries a load counter
  (`EngineSnapshot::loadEpoch`, one more for every session or file load, never for an edit) and the
  import's starting CC values (`initialCcs`, SFZ `set_ccN`). A swap to a new load counter applies
  them as controller events at the swap, on the channel the MPE layout leaves for global
  controllers (16 when channel 1 is an MPE member channel, else 1); numbers from 120 up (channel
  mode messages) are skipped. An edit keeps the player's CCs. Tested in `AgateTests "[import][sfz]"`.
- **The latch across loads.** The publisher stamps each snapshot with a key-switch epoch
  (`EngineSnapshot::keySwitchEpoch`); the instrument host starts a new one for every load (session,
  file) and every edit of the key-switch keys. A swap to a new epoch latches the snapshot's
  `keySwitchLatched` (else its default); within an epoch the rule above holds. `reset()` returns to
  the switch the last load or key-switch edit set, not to `keySwitchDefault`: hosts reset after
  restoring a session (prepare, a transport stop), and the saved articulation must survive it. The
  engine publishes the latch with its epoch in one atomic (`EngineTelemetry::keySwitch`) at each
  change; a save reads it there (`../../plugin/NOTES.md`, *State*). Rejected: a message-thread
  write into the engine's latch (it races the audio thread's key switches and the snapshot swap),
  and comparing the latch field alone at the swap (restoring the same session twice would keep a
  latch pressed in between).
- **Legato's hand-over** (*Mono, legato, glide*): the selection's first pass hands each voice to a
  zone of its own group; zones the key selects whose group has no voice wait, and a second pass
  gives them the voices nothing took. A voice taken by nobody stays on the line unless a voice
  already carries it.
- **Underruns.** A streaming voice whose ring holds fewer than `1.25 × ratio × (16 + 96)` frames at
  a tick fades out over 2 ms, counted once; offline, it waits for the data (`StreamPort::waitForData`)
  and fades only if the data never comes.
- **Not prepared, or no Main bus:** the block is silent and the clock does not move, so the grid
  stays absolute when processing resumes.

Not built in part a: the Flex voices' own cap (M2), an end-to-end run with the real player, voice
DSP and stream (the processor's integration).

**The instrument data model** (`Instrument.h`, `InstrumentModel.{h,cpp}`) was built in M1 part a
with the `.agate` document and builds with it (`AgateTests_formats`, `../../formats/NOTES.md`,
*Implementation (M1)*):

- `drawId` re-draws while the candidate is taken; `isCanonicalId` checks the prefix and 8 lowercase
  hex digits, but any non-empty unique string is a valid ID. `newHandle` is a process-wide atomic
  counter; `assignHandles` gives every object a fresh one, `clearRunTimeFields` zeroes handles and
  the `missing` marks (for comparisons).
- `newInstrument` is one group, *Group 1*, and the three default slots of *Mod matrix* at amount 0.
- `mergeInstrument` re-draws a colliding ID and every reference follows (zones' samples, slots'
  scopes); a sample with the same ID, paths, fingerprint and container is shared, not copied. `pasteZones` and
  `pasteGroup` re-draw only colliding IDs.
- `validate` clamps every field to this file's ranges and repairs relations (*Implementation (M1)*
  of the formats NOTES lists them); it is idempotent and never removes a dangling reference.
- `UnknownProperties` (the reader's bag of keys it does not know) keeps an index from
  `(within, key)` to position; change `items` through `set` and `erase`, which keep it current.
  Rejected: a plain linear search (a hostile 100,000-key document took 21.5 s to read).

## M1 test plan

Executables follow the siblings (CLAUDE.md, *Verify what you changed*): `AgateTests_engine` (this
folder), `AgateTests_player`, `AgateTests_stream`, and `AgateTests` (processor, parameters, state).

| Tag | Unit tests in `AgateTests_engine` |
|---|---|
| `[model]` | document IDs stable across save and load; merge and paste re-draw colliding IDs; run-time handles never reused (these in `AgateTests_formats`, which builds `Instrument*.cpp`); snapshot build (per-key tables, handle maps) |
| `[snapshot]` | swap at block start; the draining list holds an old snapshot while a voice uses it and releases it after; a full list defers the swap; the latest pending wins; *Edits during playback* rows (level edit glides, sample replace kills, delete kills); a key-switch edit takes the new default, a new key-switch epoch the saved latch, and `reset()` returns to it |
| `[select]` | each rule alone and combined; key switch last, down, up, previous, the default switch; key-switch keys play nothing; CC range edges; articulation from CC and from the note; channel range with MPE; bend range; tempo range; legato only, first only |
| `[roundrobin]` | chain cycle per (chain, key), shared positions play together, a chain no group reaches does not advance; random never repeats for length ≥ 2 and covers all positions (χ² over 10 000 draws); zone round robin per (group, key); random ranges share one draw; sequences reproducible from the seed |
| `[crossfade]` | complementary pairs sum to 1 (linear), power 1 (equal power) on every overlap key; linear dB curve; CC source starts every layer and follows the CC |
| `[release]` | release groups fire at release, after the pedal; decay law in dB/s; −96 dB floor; one-shot behaviour |
| `[voices]` | cap counting; overflow fades; stealing order (released quietest, then held older than 50 ms quietest, then oldest); voice limit; note polyphony and self-mask; forced cut counted |
| `[choke]` | directional choke (`chokedBy`), the symmetric case, *release* mode; fade length; CLAP choke wildcards; CC 120, CC 123 |
| `[mono]` | mono retrigger and return to held key; legato glide without retrigger; hand-over to another zone with copied envelopes; glide time and rate modes; pedals (sustain, sostenuto) |
| `[envelope]` | each segment against its closed form within 10⁻⁹ (double); curves at c = −1, 0, 1 on every stage, c = 1 equal to the overshoot form; exact arrival; additive time offsets and octave modulation; time modulation bends without a step; velocity curves; ENV 1's floors |
| `[lfo]` | shapes' values at phase points; free and synced rates; poly phase at note-on; random phase from the draw; mono sync anchored (re-anchor on jump, not on steady blocks); delay and fade |
| `[matrix]` | slot formula with curve, invert and Via; group scope; each source's range; each target's unit, limit and clamp; note-on-only targets; mono-LFO targets ignore voice sources |
| `[filter]` | each type's response against its bilinear design within 0.01 dB to 0.45·fs; passband against the analogue prototype (*Proposed changes*, 1); ladder at small level against the linear ladder; stability over r = 0…1 and cutoff sweeps; type-change crossfade |
| `[drive]` | the curve's limits (d → 0 is x; full scale stays); ADAA against the closed form; aliasing rows of *Drive* within 3 dB of the simulation; on/off crossfade |
| `[expression]` | CLAP expression semantics (value, not cumulative; at note-on sample); MPE member mapping; poly AT; CC 7, 10, 11 law; per-note macro offsets; voice-end reports |
| `[timing]` | events at every offset in a tick give the same render as the same events at block sizes 1 and 512; off-grid start; tick grid absolute |
| `[outputs]` | zone and group buses; a disabled bus falls back to Main; every bus written each block; Volume and CC 7, 10, 11 on the buses; telemetry |
| `[midi]` | `MidiDecoder`: channel messages, RPN 6 as the MPE configuration message |
| `[control]` | underrun fade and offline wait; start ramp; the engine's own targets (pitch, level, volume, pan, loop); host parameters and offsets into the voice's control; gate 1's exact identity; reset; rate scaling |
| `[clicks]` | *Click-free events* at unit level (no processor) |
| `[realtime]` | allocation counter over a full event script; RTSan run (`AGATE_RTSAN`) |

**`AgateMeasure`** (`tools/measure`, the measurements in `tests/support`, shared with
`tests/GateTests.cpp`, as Basalt's; built in M1 part b), each subcommand exiting 0 when every gated
row passes, 1 when one fails, 2 on a usage error; `--quick` for CI's grid, `--rate`, `--tsv`,
`--jobs N` (default 2, the engine-only grids; the processor's rows run one at a time, the store being
the message thread's), `--dump DIR` (clicks: each render as float32), `--cpu N` (perf: the
measuring thread pinned to core N; on the reference, `--cpu 4`; a run whose 1-minute load average
is above 2 is void):

| Subcommand | Gate | Does |
|---|---|---|
| `identity` | 1 | the identity grid through the engine (every tier, resident and streaming) and through the processor (real-time tiers resident and paced streaming, Render offline streaming) |
| `aliasing`, `passband` | 2, 3 | the player's grids through the engine (`../player/NOTES.md`, *Gates*) |
| `clicks` | 4 | every row of *The events*, crest per channel, each row checked against the observer's kill and the bus that must carry the new voice |
| `seams` | 5 | periodic material and the VSCO loops through the engine (`../player/NOTES.md`) |
| `stream` | 6 | `../stream/NOTES.md`, *Gate 6*, through the engine, paced in real time; a streaming chord replaced at one sample (offline gated, paced reported) |
| `determinism` | 7 | the event script at every block size, all 18 channels; `golden` checks or (with `--update-golden`) re-records the tier goldens |
| `perf` | 12 | per-voice cost rows at r 0.5, 1 (copy, reported), 1.02, 2, 4; 64 voices; 64 voices streaming files from disk (`.cache/agate/perf`), unpinned |
| `selftest` | — | each measurement on a known answer (a known spur and gain, a seamless and two broken loops, the counters, a file's −0.0 through the engine; the click crest's are the gate kit's, `[gatekit]`) |

The filter response table (*Filters*) stays in `AgateTests_voice` (its `[filters]` rows measure the
voice's bank against the bilinear design and the analogue prototype); `AgateMeasure` has no
`filters` subcommand (**Agate's design**, M1b: the same measurement in two places would drift).

## Proposed changes to PLAN.md

Applied in the M0 integration (2026-12-02), except item 6's ENV 1 defaults: ENV 1's times and
defaults are the frozen amp parameters' (*Envelopes*).

1. ***Engine*, Filters, "Measured":** replace "matches the analogue prototype within 0.1 dB to 0.4 ×
   Nyquist" (unreachable for a bilinear filter: *Filters*, measured) with: "each type matches its
   bilinear (prewarped) design within 0.01 dB to 0.45·fs (the implementation), and its analogue
   prototype within 0.1 dB in the passband (where the prototype is above −3 dB) for f ≤ 0.4 ×
   Nyquist and cutoffs up to 4 kHz (LP and HP 12 and 24, the ladder at k = 0); the stopband's
   warping is reported".
2. ***Engine*, Voices:** "with a 6 ms fade (sfizz's measured policy)" → "with a 6 ms raised-cosine
   fade (sfizz's fast-off time)": sfizz's 6 ms is `Default::offTime`, and its default stealer is
   *oldest*; nothing in its sources measures the policy. State the stealing order of *Voices* and
   the pool of cap + 32.
3. ***Gates* 4:** name the metric (third-difference crest on a 220 Hz sine sample, ≤ −60 dB, the
   family's) and the events of *Click-free events*; require raised-cosine fades (a 6 ms linear fade
   measures −46.9 dB); add the underrun, mute and edit rows as reported.
4. ***Gates* 7:** add what it requires: an absolute 16-sample grid, sample-accurate events, no
   per-block state, a tempo anchor, no underrun; parameters fixed (they are read per block).
5. ***Engine*, Group:** add the crossfade source (velocity, or a CC or macro, continuous), which gives
   gate 4's "group crossfade" its meaning and lets the mod wheel morph dynamic layers; round-robin
   counters per (set, key).
6. ***Engine*, Envelopes:** DAHDSR with the exact segment laws of *Envelopes*; ENV 1's decay and
   release floor at 2 ms and a 0.5 ms output smoother; ENV 1 release default 50 ms.
7. ***Engine*, Mod matrix:** the source and target lists of *Mod matrix* with units, limits and
   rates; amounts in the target's unit; a *Constant* source; three default slots; Sample start's
   reach capped at 20 s (it sets the preloaded head, `../stream/NOTES.md`); loop position and length
   bounded to one loop length and ×0.5…×2.
8. ***Engine*, Voice:** drive as `tanh (d·x)/tanh (d)` at 2× with first-order ADAA (measured);
   the filter type list (12 entries, the ladder an LP 24) and per-filter key tracking.
9. ***Expression*:** CLAP tuning, volume and pan are applied to the voice directly (they are
   statements of value with defined units); pressure, brightness, expression and vibrato are sources;
   MPE pressure and poly aftertouch share Note pressure; CC 7, 10, 11 respond by default.
10. ***Engine*:** zones and groups carry the same offsets (filters, drive, envelope times and
    sustain) so the control bar's *Edit at Zone* has values to edit.
11. ***References*, Engineering:** add the sfizz and Shortcircuit XT files read (commits above), CLAP
    1.2.7 `events.h`, Parker, Zavalishin & Le Bivic (DAFx-16, record only), Zavalishin's *The Art of
    VA Filter Design* (record only).

## Not verified

- The MPE specification's text (initial CC 74 value, configuration message details): not opened;
  the MPE rows are the common reading.
- The MIDI volume curve `40·log10 (v/127)` for CC 7 and 11: from common practice, the GM2 text not
  opened.
- Shortcircuit XT's voice manager (stealing): in a submodule, not read.
- Every *measured (simulation)* figure is Python on the stated equations. The 2× drive figures used
  a FIR resampler, not `Oversampler2x`; the voice's figures in C++ are in `voice/NOTES.md`.
- Whether 2× drive fits the per-voice budget: Gate 12 in M1.
- The ladder's half bass restore (x' = (1 + 0.5k)·x) and Peak's Q = 2 are taste, to confirm by
  listening.
