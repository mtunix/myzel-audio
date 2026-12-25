# Formats: the instrument document, packs, session state, import and export

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

Agate's file formats (`PLAN.md`, *Formats*, *Browser*, *Content*): the native `.agate` document,
the `.agatepack` bundle, how the host session holds an instrument, the relink algorithm, the four
importers (SFZ, SF2/SF3, Bitwig `.multisample`, Decent Sampler `.dspreset`/`.dslibrary`), the two
exporters (SFZ, `.multisample`), the test material for Gate 10 and Gate 11, the content licences
and the name screen. Code lives in `src/formats/` and compiles into `AgateDsp` (`DSP_SOURCES`), so
the tests and `AgateMeasure` link it without the editor. Product names appear only here and in
`PLAN.md`.

Status: M0 specification (2026-12-02), nothing built; reconciled with the engine on 2026-12-02 (the
M0 integration): **the semantics, units and ranges of every instrument field are
`../dsp/engine/NOTES.md`'s; this file is their JSON spelling** and the importers' conversions. M1
implements the `.agate` document and the session state (*Milestones*: M1 `.agate` save and load);
M3 the rest. **M1 part a (2026-12-03)** built the `.agate` reader and writer, the fingerprint, the
session child's API and relink steps 1a–1b, with the instrument data model
(`../dsp/engine/Instrument*.h`); its decisions beyond this specification are *Implementation (M1)*.
Each statement is marked:

- **source**: read in the cited document, at the section given;
- **measured**: computed in this run on the files named, by the method given (scripts in the M0
  session's scratchpad, not kept; each method is described well enough to repeat);
- **Agate's design**: our choice, with the reason;
- **inference**: reasoning from sources, not measured;
- **not verified**: looked for and not found, or not read.

## Sources

| Source | What it gives | Read |
|---|---|---|
| JUCE 9.0.5, `juce_core/zip/juce_ZipFile.{h,cpp}` (the pinned CPM checkout) | `ZipFile::Builder` writes stored entries at compression level 0 (method 0), buffers each entry whole in a `MemoryOutputStream`, writes 32-bit sizes and offsets and a 16-bit entry count, no Zip64; `ZipFile` reads 32-bit sizes only; a stored entry's stream seeks (`ZipInputStream::setPosition`), and a `ZipFile` built from a `File` opens one `FileInputStream` per entry stream | read |
| JUCE 9.0.5, `juce_core/json/juce_JSON.cpp`, `juce_core/text/juce_String.cpp` (`serialiseDouble`) | integers parse into `int64` with no overflow check; doubles written with at most 15 decimal places by default | read |
| JUCE 9.0.5, `juce_audio_plugin_client_LV2.cpp` (state save/restore) | the LV2 state is `getStateInformation` as base64 in an `atom:String`, flags `POD | PORTABLE`; no `state:mapPath` anywhere in the wrapper | read |
| JUCE 9.0.5, `juce_WavAudioFormat.cpp`, `juce_AiffAudioFormat.cpp` | metadata keys for `smpl` (`MidiUnityNote`, `Loop0Start`…), `inst` (`MidiUnityNote`, `LowNote`, `HighNote`, `Gain`), `acid` (`acid tempo`, `acid beats`, `acid root note`…), AIFF `INST` and cue markers | read (key names only) |
| clap-juce-extensions at the pinned commit, `src/wrapper/clap-juce-wrapper.cpp`, `include/clap-juce-extensions/clap-juce-extensions.h` | `stateSave`/`stateLoad` call `getStateInformation`/`setStateInformation`; no `state-context` extension; `supportsPresetLoad` exists | read |
| CLAP headers bundled with it, `clap/ext/state-context.h` | `CLAP_STATE_CONTEXT_FOR_PRESET`, `…_FOR_DUPLICATE`, `…_FOR_PROJECT` | read |
| SFZ format site, `sfzformat/sfzformat.github.io` (CC0), branch `source`: `data/sfz/syntax.yml` (every opcode with version, type, default, range, aliases), header pages, opcode pages (`#define`, `#include`, `default_path`, `octave_offset`, `note_offset`, `sample`, `sw_*`, `seq_length`, `lorand`, `trigger`, `rt_decay`, `group`, `off_by`, `off_mode`, `loop_mode`, `loop_start`, `loop_crossfade`, `direction`, `pitch_keycenter`, `end`, `offset`, `count`, `xfin_lokey`, `xf_keycurve`, `amp_velcurve_N`, `amp_veltrack`, `fil_type`, `cutoff`, `tune`, `polyphony`, `note_polyphony`, `output`, `ampeg_attack`) | syntax and documented semantics | read |
| sfizz (BSD-2, archived 2026-06-21), `src/sfizz/parser/Parser.cpp`, `Synth.cpp`, `Region.cpp` (`develop` branch) | where an opcode value ends; `#define` value is the first word; `$` expansion; `note_offset`/`octave_offset` add to every key-domain value, keyswitches included | read (those functions) |
| *SoundFont Technical Specification* 2.04 (E-mu, 2006), the PDF at synthfont.com | RIFF layout (§3–4), `shdr` (§7.10), generators and units (§8.1), default modulators (§8.4), precedence (§8.5), generator model (§9.4) | read: §3, §7.10, §8.1, §8.4.1–8.4.4, §8.5, §9.4 |
| FluidSynth (LGPL-2.1+), `src/sfloader/fluid_sffile.c`, `fluid_defsfont.c`, `include/fluidsynth/sfont.h` (master) | SF3: `ifil` major 3, sample type flag `0x10` (Ogg Vorbis, "non-standard compliant extension" from MuseScore's sftools), `dwStart`/`dwEnd` byte offsets of the Ogg stream inside `smpl`, loop points relative to the decoded sample | read (those functions) |
| Bitwig `multisample` repository (MIT, Copyright 2021 Bitwig): `README.md` (spec and XSD), `src/main/java/com/bitwig/multisample/*.java`, `test-data/Toy Xylophone.multisample` | the complete format | read; the test file measured (below) |
| *DecentSampler Developer Guide* (readthedocs, `stable`, 2026-12-02): *File Format Overview*, *The groups element*, *The DSLibraryInfo.xml file*, *Keyswitches*, *Voice muting for drums* | elements and attributes, defaults | read; *The modulators element*, *The effects element*, *The ui element* only skimmed |
| Decent Samples Q&A 313 (a user answer, 2024-09-08) | a `.dslibrary` is a zipped instrument folder with another extension | read; secondary, no official statement found |
| `DecentSamples/DecentSampler-Sample-Library-Examples` (MIT, Copyright 2024 Decent Samples) | 53 example presets, the boilerplate one read | read (README, LICENSE, example 001) |
| ConvertWithMoss (LGPL-3.0), `documentation/README.md`, `pom.xml`, the 21.0.0 Linux `.deb` | CLI syntax, Java 25 to build, a bundled runtime in the package | README read (installation, CLI); `README-FORMATS.md` downloaded, **not read**; the binary **not run** (*Test material*) |
| xxHash (BSD-2), `doc/xxhash_spec.md`, `tests/sanity_test_vectors.h`, `cli/xsum_sanity_check.c` | XXH64 algorithm, 8,322 test vectors and their buffer generator | read |
| Creative Commons, *Attribution 3.0 Unported* legal code (the copy in the Salamander SFZ repository) | §4(a), §4(b) | read |
| Content and licence pages: Versilian Studios *VSCO 2 Community Edition* page, `sgossner/VSCO-2-CE` and `sgossner/VCSL` (README, Readme.txt, LICENSE), archive.org item `SalamanderGrandPianoV3` (metadata API), `sfzinstruments/SalamanderGrandPiano` (README, LICENSE), `sfzinstruments/Osiris_Piano` (LICENSE), Debian `fluid-soundfont-gm` copyright | *Content* | read |

## Conventions

These hold in every format Agate writes, and importers convert into them (**Agate's design**).

- **Keys** are MIDI note numbers 0–127. **Note names** follow the source's convention: SFZ names
  C4 = 60 (its note-name range is C-1 to G9, **source**: `sw_last` page); Bitwig documents root 60
  as "C3" and Decent Sampler's boilerplate maps a file named `…-C3-…` to root 60 (**source**), so
  both name C3 = 60. Agate's own display convention is a UI setting; files store numbers.
- **Velocities** 1–127; every range is inclusive at both ends (`lo`, `hi`).
- **Positions and zone fades** are frames at the file's own rate, counted from the first frame of
  the sample's audio (0-based). **Ranges are half-open**: `end` is the first frame not played; a loop is
  `[loopStart, loopEnd)` and `loopEnd` is the frame equivalent to `loopStart` (the SF2
  definition, §7.10). Importers convert inclusive formats with `+1` (SFZ `end`, `loop_end`;
  Decent Sampler `end`, `loopEnd`). Positions are written as JSON integers; `loopStart` and
  `loopEnd` may be fractional (Bitwig allows sub-frame loop tuning, **source**: `Loop.java`).
- **Times** in seconds (zone fades excepted: frames); **levels** in dB (gain); silence is any level ≤ −144 dB (JSON has no
  −∞); **pan** −1 … +1; **coarse pitch** in semitones, **fine tune** in cents; **pitch
  tracking** a factor, 1 = 100 % (every imported format has a continuous key track: SFZ
  `pitch_keytrack` in cents per key, SF2 `scaleTuning`, Decent Sampler `pitchKeyTrack` 0–1,
  Bitwig `track` 0–2, **source**); **frequencies** in Hz; **curves** −1 … +1 with 0 linear
  (the engine's NOTES define the shape law, κ = c·ln 1001; positive bends a stage toward its end
  level early; decay and release default to +1, the engine's exponential); **tempo** in BPM;
  **beats** in quarter notes; **host parameters** in the parameter's own unit (*Globals*).
- **Identifiers** (`id` of groups, zones, samples, slots) are strings unique within one document,
  written as 8 lowercase hex digits from a random 32-bit number with a one-letter prefix (`g`,
  `z`, `s`, `m`); readers accept any non-empty string. They are how the matrix, the UI state and
  the Quick page refer to objects; they never change once written. Merging two instruments
  re-draws an ID only on a collision. The engine gives each object a run-time handle on load; the
  document never stores one.
- **Frozen strings:** every key and enumeration value in this file is frozen at M1 like a
  parameter ID (CLAUDE.md, *Frozen identifiers*). A new meaning gets a new key.
- **Decimal numbers in XML** (`.multisample`, Decent Sampler) are read by `json::parseDecimal`: the
  whole trimmed text or nothing, in any C locale (Settled 104: Apple's libc++ has no floating-point
  `std::from_chars`).

## `.agate`: the instrument document, schema v1

A UTF-8 JSON document (no BOM written; a BOM read is skipped), at most 64 MiB (larger is refused
as damaged). One instrument per file. The file is also Agate's preset: the browser lists `.agate`
files and the header's instrument field loads them (*Presets* below).

### Top level

```json
{
  "format": "agate",
  "version": 1,
  "minReaderVersion": 1,
  "meta": { "name": "Felt Upright", "author": "", "description": "", "category": "Keys",
            "keywords": ["felt", "piano"], "licence": null,
            "generator": { "name": "Agate", "version": "1.0.0" }, "importedFrom": null },
  "settings": { "embedSamplesInSession": false },
  "globals": { "volume": 0, "pan": 0, "tune": 0, "glide": 0, "polyMode": "poly", "macro1": 0,
               "…": "every host parameter but quality, below" },
  "voice": { "…": "instrument-level voice settings, below" },
  "samples": [ { "id": "s1a2b3c4d", "path": "Samples/felt_C3_vl1.wav", "…": "below" } ],
  "groups": [ { "id": "g0f1e2d3c", "name": "Sustain", "zones": [ { "id": "z9a8b7c6d", "…": "below" } ] } ],
  "matrix": [ { "id": "m00000001", "source": { "id": "velocity" }, "target": { "id": "filter1.cutoff" },
                "amount": 1.5, "…": "below" } ],
  "macros": [ { "name": "Brightness" } ],
  "quick": null,
  "ui": { "view": "map", "…": "below" },
  "extensions": {}
}
```

| Key | Type | Meaning |
|---|---|---|
| `format` | `"agate"` | identifies the document; anything else is refused |
| `version` | integer | schema version this document was written with (1 here) |
| `minReaderVersion` | integer | the lowest schema version that plays it correctly (*Compatibility*) |
| `meta` | object | name, author, description, category, keywords; `licence` (below); `generator`; `importedFrom` (`{format, path, fingerprint, date}` when the instrument came from an importer) |
| `settings` | object | `embedSamplesInSession` (*Host session state*). Quality, the preload size and *Load into RAM* are the machine's choices, never the document's: Quality in the session, the other two in `UserSettings` (`../dsp/stream/NOTES.md`) |
| `globals` | object | the host parameters' values (*Globals*) |
| `voice` | object | instrument-level voice: below |
| `samples` | array | the sample table: every audio source the zones use, once |
| `groups` | array | groups in display order, each with its zones |
| `matrix` | array, ≤ 24 | modulation slots in display order |
| `macros` | array of 8 | `name`; the values are `globals.macro1` … `macro8` |
| `quick` | object or null | the Quick page (*Quick and slices*); null when the instrument was never shown in Quick |
| `ui` | object | the instrument's own UI state (*UI state*) |
| `extensions` | object | reserved for later versions' additive data; preserved verbatim |

`meta.licence` is `{ "spdx": "CC-BY-3.0", "attribution": "Salamander Grand Piano V3 by Alexander
Holm …", "url": "…" }` or null. The factory pack fills it on every instrument (*Content*), so the
browser can show the terms next to the sound and an export carries them (**Agate's design**).

### Globals

The 21 host parameters that belong to the instrument (all but `quality`), keyed by parameter ID, in
the parameter's own unit and range (`../plugin/NOTES.md`, *Parameters*): `volume` dB, `pan` −100 …
+100, `tune` semitones, `glide` ms, `polyMode` the choice name in lower case (`poly`, `mono`,
`legato`), `macro1` … `macro8` %, `filter1Cutoff`, `filter2Cutoff` Hz, `filter1Resonance`,
`filter2Resonance` %, `ampAttack`, `ampDecay`, `ampRelease` ms, `ampSustain` %. They are stored
here once and nowhere else in the document; loading an instrument sets the parameters from them in
one undo transaction, as a preset does; a missing key takes the parameter's default. Importers
write here whatever maps to a host parameter (a global tune, glide, the amp envelope's ADSR, the
first filter's cutoff), clamped to the parameter's range and reported when clamped.

### Voice (instrument level)

| Key | Contents |
|---|---|
| `bendUp`, `bendDown` (semitones, 0–96) | bend range (*Expression*) |
| `glideMode` | `time` or `rate` |
| `polyphony`, `flexPolyphony` | the cap (1–256, default 64), the Flex cap (1–64, default 16) |
| `mpe` | `{ "mode": "off", "bendRange": 48 }`, `mode` ∈ `off lower upper both` (an RPN 6 message overrides it for the session) |
| `articulationCc`, `volumeCcs`, `seed` | as the engine's *Instrument* table; `articulationCc` null when none |
| `drive` | 0–1, the voice's one drive stage before the filters |
| `filters` | `{ "routing": "serial", "blend": 1, "filter1": F, "filter2": F }`; F = `{ "type": "off", "slope": 12, "keyTrack": 0, "keyCenter": 60 }`, `type` ∈ `off lowpass bandpass highpass notch peak ladder`, `slope` ∈ 12, 24 (ignored by `ladder`, a 24 dB low-pass), `keyTrack` a factor (1 = cutoff follows the key 1:1); cutoff and resonance are `globals`. With the engine's formula, serial at `blend` 1 is F2 after F1 |
| `envelopes` | `env1` (amplitude), `env2`, `env3`, each `{ "delay", "attack", "hold", "decay", "sustain", "release", "attackCurve", "decayCurve", "releaseCurve", "velocity" }`: times in s, `sustain` a linear level 0–1, curves −1 … +1 (defaults 0, 1, 1), `velocity` the sensitivity 0–1. `env1` has no `attack`, `decay`, `sustain`, `release`: they are `globals` |
| `lfos` | `lfo1` … `lfo4`, each `{ "wave", "rate", "sync", "syncRate", "mode", "delay", "fade", "phase", "randomPhase" }`: `wave` ∈ `sine triangle sawUp sawDown square sampleHold smoothRandom`, `rate` Hz, `syncRate` a note value string (`"1/4"`, `"1/8T"`, `"1/16D"`), `mode` ∈ `poly mono`, `delay` and `fade` s, `phase` 0–1 |
| `velocityCurve` | amplitude response to velocity: `{ "preset": "square" }` (the default) or `{ "points": [[1, 0.1], [64, 0.4], [127, 1]] }` (breakpoints, velocity → linear gain, interpolated linearly between points). Presets: `square` (gain = (v/127)², SFZ `amp_veltrack=100`, **source**: `amp_veltrack` page), `linear` (gain = v/127), `sf2Concave` (SF2 velocity-to-attenuation default modulator, 960 cB concave, §8.4.1) |
| `keySwitch` | `{ "lo": 24, "hi": 35, "default": 24, "latched": 30 }` or null: the keys that act as switches (they never sound) and the switch active after loading. `latched` is the switch latched (mode `last`) when the instrument was saved, in force after loading instead of `default`; absent when none was pressed since loading or it is the default, so a document without it (written before the field) loads with `default`. Additive: no new `version` or `minReaderVersion`, an older reader keeps it as an unknown key and plays `default` |

### Samples

The sample table names each audio source once; zones refer to it by `id`, so a relink fixes every
zone that uses a file at once.

| Key | Meaning |
|---|---|
| `id` | identifier |
| `name` | display name (the file name by default) |
| `path` | relative path, `/`-separated, from the document's folder (inside a pack: from the pack root) |
| `absolutePath` | the native absolute path at the last save |
| `fingerprint` | `{ "size": 1234567, "xxh64": "b1f497aae57dea9d" }` (*Fingerprint*) |
| `container` | absent for a plain audio file; otherwise where the audio sits: `{ "type": "zip", "entry": "samples/a.wav" }` (a `.multisample`, `.dslibrary` or `.agatepack` read in place; `path` then names the zip) or `{ "type": "sf2", "index": 12, "pair": 13, "sampleName": "Piano C4" }` (an SF2/SF3 sample header, `pair` the linked right sample of a stereo pair, `path` the `.sf2`) |
| `info` | cached `{ "frames", "rate", "channels", "bits", "format" }`: shown while the file is missing, and compared on load (a different frame count marks the file *changed*) |

### Groups

| Key | Meaning |
|---|---|
| `id`, `name`, `tint` | `tint` an index into the group palette (DESIGN, M4) |
| `level` (dB), `pan`, `output` | `output` 0 = Main, 1–8 = the auxiliary pairs |
| `mute`, `solo` | booleans |
| `offsets` | `{ "env1": {…}, "env2": {…}, "env3": {…}, "filter1": {…}, "filter2": {…}, "drive": 0 }`: additive offsets to the instrument's voice (times in s, sustain as level, cutoff in semitones, resonance and drive in their 0–1 units; absent keys are 0). The engine clamps the sums (`../dsp/engine/NOTES.md`, *Offsets*); zones carry the same object |
| `xfadeCurve` | `linearDb`, `linearGain`, `equalPower` (the curve for every key, velocity and CC crossfade of this group's zones) |
| `xfadeSource` | what the zones' `xfade.velocity` widths measure: `{ "id": "velocity" }` (the default), `{ "id": "cc", "cc": 1 }` or `{ "id": "macro", "index": 1 }` (the engine's *Crossfades*) |
| `rules` | the selection rules, combinable (all must hold), each absent when unused: `keySwitch: { "lo", "hi", "mode" }` (`mode` ∈ `last` (latching, SFZ `sw_last`), `down` (held), `up` (not held), `previous` (the previous note)); `cc: [{ "cc", "lo", "hi" }]` (up to 4); `articulation: { "lo", "hi" }` (the ID's source is the instrument's `articulationCc` or the processor's per-note articulation); `channel: { "lo", "hi" }` (1–16); `bend: { "lo", "hi" }` (−1 … +1, normalised; importers divide SFZ's −8192 … 8191 by 8192); `tempo: { "lo", "hi" }` (BPM); `trigger` ∈ `attack release first legato`; `releaseIgnoresSustain` (SFZ `release_key`); `releaseDecay` (dB per second the note was held); `releaseVelocity` ∈ `noteOn release` (which velocity a release-triggered voice uses); `roundRobin: { "chain", "position", "length", "mode" }` (below) |
| `voiceLimit` | 0 = none |
| `extensions` | an object of importers' additive data (`{"multisample": {…}}`), kept verbatim; zones carry the same key |
| `notePolyphony`, `noteSelfMask` | 0 = none; per key, with SFZ's velocity self-mask (default on) |
| `choke` | `{ "class": 0, "chokedBy": [], "fade": 0.006 }`: a new voice of class *c* (1–32) stops every sounding voice whose group's `chokedBy` contains *c*; `fade` in s (0.002–0.5) or `"release"`. A symmetric choke is `class: 4, chokedBy: [4]` |
| `zones` | the zones |

**Round robin** (**Agate's design**, so that every imported format maps without loss): a group
with `roundRobin.chain` takes part in a rotation with every group of the same chain name, at
`position` (1-based) of `length`; `mode` is `cycle` or `random` (random never repeats the last
position). A zone may carry its own `roundRobin: { "position", "length" }`, rotating among the
zones of its group that cover the same key and velocity (SFZ `seq_position` inside one group,
Bitwig `zone-logic="round-robin"`). Random selection by range (SFZ `lorand`/`hirand`) is a zone's
`random: { "lo", "hi" }`, a uniform draw in [0, 1) per note-on shared by every zone of the
instrument. The engine's NOTES fix the counters: per (chain, key) for chains, per (group, key)
for zone round robin.

### Zones

| Key | Meaning |
|---|---|
| `id`, `name`, `sample` | `sample` a sample-table `id`; null for a zone whose sample was removed |
| `key: { "lo", "hi", "root" }`, `velocity: { "lo", "hi" }` | mapping; `root` the key that plays the sample at its own pitch |
| `fineTune` (cents), `pitchTrack` (factor 0–2, default 1) | pitch |
| `level` (dB), `pan`, `keyLevel` (dB per octave from the root) | level |
| `xfade` | `{ "key": { "in": 0, "out": 0 }, "velocity": { "in": 0, "out": 0 } }`: the engine's fade widths inside the zone's range (keys; velocity steps, or the group's `xfadeSource` CC or macro steps), fading in from the range's low edge and out to its high edge, curve from the group; absent when all four are 0. A CC crossfade is a velocity-style fade on the group's `xfadeSource` |
| `start`, `end` | frames, `[start, end)`; `end` null = the end of the audio |
| `fadeIn`, `fadeOut` (frames), `anchor` (a frame in `[start, end)`, default `start`: the frame that lands on the beat under Follow tempo; not a pre-roll) | |
| `reverse`, `oneShot` | booleans |
| `loop` | `{ "mode": "off", "start", "end", "crossfade", "crossfadeShape", "playToEndOnRelease" }`; `mode` ∈ `off forward reverse alternate`; `crossfade` in frames; `crossfadeShape` ∈ `equalGain equalPower correlated` (default `equalGain`, the linear pair), `crossfadeR` (−0.5 … 1, default 1) for `correlated`; `playToEndOnRelease`: on note-off leave the loop and play on (SF2 `sampleModes` 3, Decent Sampler `loopDuringRelease="false"`) |
| `output` | null = the group's |
| `roundRobin`, `random` | as above |
| `offsets` | as a group's |
| `flex` | null or `{ "enabled", "type", "mode", "speed", "tempo", "tempoSource", "beats", "rendered", "renderedLength" }`: `type` ∈ `rhythmic tonal` (default `rhythmic`, `../dsp/flex/NOTES.md`); `mode` ∈ `keepSpeed followTempo`; `speed` a factor; `tempo` the recorded BPM; `tempoSource` ∈ `acid grid loopLength manual`; `beats` for `loopLength`; `rendered` a sample `id` written by *Render Flex*, or null; `renderedLength` (written when non-zero, *M2*) the rendered file's frames up to the zone's end, before the stretcher's tail (`../dsp/flex/NOTES.md`, *Render Flex*) |
| `slice` | null or `{ "index": 3 }`: this zone is slice 3 of a Quick slice set (*Quick and slices*) |
| `missing` | never written: the run-time mark for a zone whose sample did not resolve |

### Matrix

```json
{ "id": "m3c2b1a00", "bypass": false, "scope": null,
  "source": { "id": "cc", "cc": 74, "invert": false, "curve": { "preset": "linear" } },
  "via": { "id": "modWheel", "invert": false },
  "target": { "id": "filter1.cutoff" }, "amount": 24.0, "amountAtViaMin": 0.0 }
```

The slot's formula, ranges and units are the engine's (`../dsp/engine/NOTES.md`, *Mod matrix*);
these are their names.

- `source.id` ∈ `velocity releaseVelocity key random env1 env2 env3 lfo1 lfo2 lfo3 lfo4 bend
  modWheel aftertouch notePressure noteSlide noteExpression noteVibrato cc macro constant`; `cc`
  adds `"cc": n`; `macro` adds `"index"` 1–8. `aftertouch` is channel pressure; `notePressure`
  takes poly aftertouch, MPE pressure and CLAP pressure, `noteSlide` MPE CC 74 and CLAP brightness,
  `noteExpression` and `noteVibrato` the CLAP expressions of those names.
- `target.id` and unit: `pitch` (semitones), `sampleSelect` (velocity steps), `sampleStart`
  (fraction of the reach), `loopPosition` (loop lengths), `loopLength` (octaves),
  `filter1.cutoff`, `filter2.cutoff` (semitones), `filter1.resonance`, `filter2.resonance`,
  `drive`, `filterBlend` (their 0–1 units), `amp.level` (gain factor added to 1; SFZ
  `amplitude_onccN` maps with an inverted source), `amp.volume` (dB, SFZ `volume_onccN`), `pan`
  (−1 … +1), `lfo1.rate` … `lfo4.rate` (octaves), `lfo1.depth` … (added), `env1.delay`,
  `.attack`, `.hold`, `.decay`, `.release` … `env3.*` (octaves), `env1.sustain` … (level added),
  `glide` (octaves), `flex.speed` (octaves, M2).
- `amount` is in the target's unit at a source value of 1; with a Via, `amountAtViaMin` is the
  amount at the Via's minimum (default 0). `curve` is a preset (`linear`, `slowStart`,
  `fastStart`, `switch`) or breakpoints (`{ "points": [[0, 0], [95, 1], [127, 1]] }`, x in 0–127
  for MIDI sources, −1 … +1 for bipolar ones), so an SFZ `<curve>` maps exactly.
- `scope`: null (every voice) or `{ "group": "<id>" }` (voices of that group only). An importer
  whose source modulates per group (SFZ `cutoff_ccN` under one `<group>`) uses one slot per
  distinct (source, target, amount, curve, scope); slots beyond 24 are dropped and reported.

Importers convert into these units: a source format's seconds-added envelope modulation becomes an
octave amount at the zone's base time (`approximated`), cents become semitones, % amplitude a gain
factor.

### Quick and slices

`quick` is `{ "mode": "classic", "classic": {}, "oneShot": {}, "slice": {…}, "record": {…} }` with
`mode` ∈ `classic oneShot slice record`. Quick is a view of a one-group instrument (`PLAN.md`,
*Two depths*): its playback settings are the group's single zone (Classic, One Shot) or the
group's zones (Slice), so nothing in `quick` duplicates zone data. It keeps only what has no zone
equivalent:

- `slice`: `{ "method": "transient", "sensitivity": 0.5, "divisions": 16, "beatDivision": "1/16",
  "startKey": 36, "keyMode": "chromatic", "playMode": "gate", "fadeIn": 0.001, "fadeOut": 0.005 }`
  (the fades in seconds, written into each slice zone in frames),
  `method` ∈ `transient beat equal manual`, `keyMode` ∈ `chromatic white black`, `playMode` ∈
  `gate toEnd`. The slices are the zones with a `slice` object; their `start`/`end` are the
  markers. **The zones are the truth:** a reader that knows nothing of Quick still plays the
  slices; Agate re-derives the markers from the zones on load.
- `record`: `{ "start": "now", "threshold": -40, "maxSeconds": 60 }`, `start` ∈ `now threshold`.
- `classic.zones`, `slice.zones` *(M2)*: the inactive mode's zones, an array in this document's
  zone spelling, kept while the other mode plays so a switch back never converts destructively
  (`../dsp/build/NOTES.md`, *Switching never converts destructively*). Known keys: the reader
  keeps them verbatim (no load-report note) and the writer puts them back where they were.

A document whose instrument has more than one group, or whose group has zones on different
samples, opens in the full view even if `quick.mode` is set (`PLAN.md`: a one-group instrument
opens in Quick).

### UI state

`ui` carries the state that belongs to the instrument (`PLAN.md`, *Formats*): `view` ∈ `quick map
wave mod`; `scope` (`{ "kind": "instrument" }`, `{ "kind": "group", "id" }`, `{ "kind": "zone",
"id" }`); `selection` (`{ "groups": [], "zones": [] }`); `map` (`{ "keyLo", "keyHi", "velocityZoom"
}`); `wave` (`{ "zone", "start", "end" }`: the visible frame range); `mod` (`{ "slot" }`);
`sidebar` (`{ "mode": "groups", "open": true }`). Window size, scale and theme stay in the session
UI keys (`common/plugin/UiState.h`), never in the document: they belong to the user's screen, not
the sound.

### Compatibility

**Agate's design**, chosen so that a newer document never silently loses data in an older Agate:

1. **Older documents:** a reader of version *N* reads every version ≤ *N* through one migration
   function per step (`v1 → v2`, …), each tested with a committed fixture of the older version.
2. **Newer documents:** if `version` > the reader's and `minReaderVersion` ≤ the reader's, the
   document loads with a note in the load report ("made with a newer Agate; some settings are not
   shown"); otherwise it is refused with the version it needs. Writers raise `minReaderVersion`
   only when an older reader would play the document *wrongly*; additive optional data does not.
3. **Unknown keys are preserved:** every object (document, group, zone, sample, slot, envelope…)
   keeps the properties it did not recognise, verbatim, and writes them back; they are dropped
   only with the object. Unknown keys are listed in the load report once per key name.
4. **Unknown enumeration values:** the field takes its default and the original value is kept
   with the unknown keys (so a re-save does not lose it); a slot with an unknown source or target
   is kept and reported, inactive through its default source or target (`none`); its `bypass` stays
   as saved, so the newer reader that re-opens it sees the slot unchanged. A value of the **wrong
   type** (a string where a number belongs) is treated the same way: the field keeps its default and
   the value is kept and written back in the key's place; a later valid duplicate of the key replaces
   it.
5. **Missing keys** take the defaults in this file. Defaults are part of the schema: changing one
   is a new version.
6. **Out-of-range numbers** are clamped on load and reported; the document is not rewritten until
   the user saves.
7. **Deterministic output:** keys in the order of this file's tables, two-space indentation, `\n`
   line ends, integers without a decimal point, every other number as the shortest text that reads
   back to the same `float` (or `double`, for sample rates) in any C locale; `-0` and non-finite
   values are written as `0`. Unknown keys follow the known ones of their object, in the order
   read. Save → load → save is byte-identical (Gate 10). JUCE's JSON (15 decimals, `var`
   properties without an order guarantee) is not used: `src/formats/Json.h` reads and prints.
8. **Large integers:** a 64-bit hash is written as a hex string, never as a number; integers parse
   exactly into `int64` and saturate beyond it (reported as `clamped`); sizes and frame counts stay
   below 2⁴⁰ after validation.

### Presets

The `.agate` document is Agate's preset, through the shared manager's document kind (built in M3:
`../plugin/NOTES.md`, *(i)*, and `common/DESIGN.md`, *Presets, A/B, session*): the list reads each
file's head for `meta.category` and the info line, a load reads the file off the message thread and
puts its text verbatim in the session's `Instrument` child, and A/B compares two documents. A preset
load is a document load (Settled 34). A CLAP host's preset discovery could list `.agate` files later through
clap-juce-extensions' `supportsPresetLoad` (**source**: the hook exists; not planned for v1).

## Fingerprint

**Agate's design:** `size` is the file's length in bytes; `xxh64` is XXH64 (seed 0) over the
file's first `min(65536, size)` bytes followed by its last `min(65536, size − 65536)` bytes (head
and tail, never overlapping), written as 16 lowercase hex digits. For a sample inside a container
the fingerprint is the container file's.

- **Why the tail too:** `PLAN.md` says the first 64 kB. 64 KiB is 0.23 s of 48 kHz 24-bit stereo
  (**inference**), and round-robin and velocity takes cut to a fixed length often start with the
  same padding of digital silence, so head-only fingerprints of equal-sized files can collide; the
  tail is a second read of the same size and separates them. Rejected: head only (the plan's
  text); a full-file hash (reads gigabytes during a relink search).
- **Why XXH64:** a fixed, documented algorithm with a public specification and 8,322 published
  test vectors (**source**), BSD-2, about 80 lines to implement in `src/formats/` with no
  dependency, 64-bit output (with the size, collisions are negligible for this use). Rejected:
  FNV-1a 64 (no published large vector set; byte-at-a-time; weaker mixing on long runs of equal
  bytes such as silence, **inference**); XXH3 (faster, but its specification is longer and the
  speed does not matter: the cost of a fingerprint is the two reads, not the hash).
- **Test values** (**measured**: a Python XXH64 written from the specification, checked against
  all 8,322 XXH64 vectors of `sanity_test_vectors.h` up to 4,160 bytes with zero failures): the
  empty input → `ef46db3751d8e999`; the ASCII bytes `abc` → `44bc2cf5ad770999`; the first 65,536
  bytes of xxHash's sanity buffer (generator in `xsum_sanity_check.c`: `byteGen = 2654435761`,
  each byte `byteGen >> 56`, then `byteGen *= 11400714785074694797` mod 2⁶⁴) →
  `b1f497aae57dea9d`. The C++ implementation (`Fingerprint.cpp`, written from the specification)
  passes all 8,322 vectors (**measured** 2026-12-03 by `AgateTests_formats "[.vectors]"` with the
  table as `length seed hash` lines in `AGATE_XXH64_VECTORS`: 8,322 checked, 0 failed); the unit test
  `[fingerprint]` carries the three values above and 254 of the vectors (every length 0–70 with both
  seeds, and a spread to 4,160 bytes).
- The browser's analysis cache is keyed by the same fingerprint (`PLAN.md`, *Browser*).

## `.agatepack`

A **stored** zip (method 0 for every entry), UTF-8 names (general-purpose flag bit 11), `/`
separators (**Agate's design**):

```
<Name>.agatepack
├── manifest.json            first entry: {"format": "agatepack", "version": 1, "instruments": ["Felt Upright.agate"], "generator": {…}}
├── Felt Upright.agate       one or more documents at the root; sample paths relative to the pack root
├── Samples/…                audio files, original bytes, original names (a clash gets " (2)")
└── Licences/…               optional: licence and attribution texts (the factory pack always has them)
```

- **Several instruments share one sample set**, so the factory pack is one `.agatepack` (*Content*).
- **Read in place:** samples stream from the pack without extraction. JUCE's `ZipFile` built from
  a `File` opens one `FileInputStream` per entry stream and a stored entry's stream seeks
  (**source**), so the loader threads read pack members exactly as files. An entry that is not
  stored (a pack re-zipped by another tool) is extracted once to the user cache folder
  (`<user cache>/Myzel Audio/Agate/extracted/<pack xxh64>/`) and played from there.
- **Writing:** JUCE's `ZipFile::Builder` writes stored entries (level 0 → method 0, **source**)
  but holds each entry whole in memory before writing it, and writes 32-bit sizes and offsets and
  a 16-bit entry count with no Zip64 (**source**). Agate writes packs with its own small writer in
  `src/formats/` (local headers with CRC-32 and sizes known in advance, streamed in 1 MiB blocks,
  central directory at the end), so a pack of large samples never needs their size in RAM. The
  same writer writes `.multisample` exports and session-state containers.
- **Limits in v1:** a pack is refused above 4 GiB − 1 or 65,535 entries, before anything is
  written, with the message to save as a folder instead: JUCE's reader has no Zip64 either
  (**source**), and the factory pack fits (*Content*). Zip64 in reader and writer is a later item.
- **Untrusted input:** entry names with `..`, a leading `/`, a drive letter or a backslash are
  refused; every size is checked against the file before reading; extraction stops at the
  declared size (Bitwig and Decent Sampler zips go through the same reader).
- **Export as pack** collects the instrument's samples as they are (FLAC stays FLAC), rewrites
  `path` to the pack-relative one and keeps the fingerprints.

**As built (M3)** (`Pack.h`, `PackZip.h`):

- **The zip layer** (`zip::`, `PackZip.h`) is Agate's own reader and writer for every zip it touches:
  packs, `.multisample`, session containers, and the Decent Sampler importer's `.dslibrary`. The
  reader finds the end record within the last 22 + 65,535 bytes and refuses Zip64 markers, more
  than one disk, a central directory outside the file, an entry count the directory cannot hold, a
  local header that is missing or names another entry, a stored entry whose two sizes differ, and
  data that runs into the directory. A name holding a NUL, `..`, a leading `/` or `\`, a drive
  letter or a backslash refuses the **whole archive**, as does a duplicate name (provisional;
  rejected: skipping the entry and loading the rest, since such a name means the archive was made
  to escape and nothing in it is trusted). Since the M3 review a name is also refused for what
  Windows cannot hold: a control character (below 0x20, or 0x7F), a component ending in `.` or a
  space, or a device name (`CON`, `PRN`, `AUX`, `NUL`, `CONIN$`, `CONOUT$`, `COM0`–`9`, `LPT0`–`9`,
  by the stem before the first `.`, any case); duplicates are compared case-folded, since
  `Felt.wav` and `felt.wav` are one file on Windows and macOS (Settled 54). The writers name what
  they write through `zip::safeComponent`, which replaces the same characters, so a pack, an
  unpack or a `.multisample` written on Linux opens everywhere. Entries copied out (`copyEntry`,
  extraction) are read with their CRC-32 checked; a stored entry **read in place** is not
  (the frame reader reads it in pieces, out of order), so a damaged stored sample plays damaged
  rather than refusing (Settled 55; rejected: a CRC pass over every stored entry at load, a
  second read of the whole pack). A deflated entry's declared size is never trusted for an
  allocation (the buffer grows as data inflates, up to the declared size at most, and the copy
  block is 64 KiB), and an entry that claims more than **100 times its compressed size plus
  64 KiB** is refused before inflating (`maxInflateRatio`, `inflateAllowance`; Settled 52): a 4 GB
  entry of zeros fits in 4 MB deflated, and would fill the cache. Audio and XML compress 1.1–10:1;
  a long silent WAV deflated past 100:1 is refused (accepted: such an entry is stored by every
  tool that writes these formats).
- **The extracted cache** (`<user cache>/…/extracted/`) is trimmed after each extraction to
  **2 GiB** (`maxExtractedBytes`), least recently opened archive first, never the archive being
  opened (an open touches its folder) (Settled 53; rejected: no bound, which grew with every
  re-zipped library ever previewed; a size per archive, which a library of many small zips
  evades).
- **Limits:** refused at 65,535 entries or more and above 4 GiB − 2 bytes (`maxEntries` 65,534,
  `maxArchiveBytes` 0xFFFFFFFE), because 0xFFFF and 0xFFFFFFFF are the Zip64 markers (provisional;
  rejected: allowing exactly 65,535 entries or 4 GiB − 1, which readers take for Zip64). Both are
  checked before a byte is written (tested with a sparse 4 GiB file and 65,535 entries); a file
  is read twice (CRC, then copy) and the write fails if it changed in between.
- **Writer:** stored, the UTF-8 flag, a fixed date (1980-01-01, so the same files pack to the same
  bytes), 1 MiB blocks, through a temporary file renamed into place.
- **Read in place:** the stream area's `FrameReader` opens a zip-container sample through
  `zip::openArchiveEntry`: a stored entry streams from the archive; a deflated one is extracted
  once, on the loader thread, to `<user cache>/Myzel Audio/Agate/extracted/<archive xxh64>/`. The
  user cache is `$XDG_CACHE_HOME` or `~/.cache` on Linux, `~/Library/Caches` on macOS,
  `%LOCALAPPDATA%` on Windows. Directories are cached per process by path, size and modification time.
- **`pack::write`** takes each sample once across the instruments (by file, or by archive and
  entry), copies an entry of another archive out as a file of its own (its fingerprint then that
  file's), keeps an SF2 whole with its container, names each document after `meta.name` (`/ \ : * ?
  " < > |` replaced by `_`), and writes `manifest.json`, the documents, `Samples/`, `Licences/` in
  that order. A sample not found is left out with its reference kept, and reported.
- **`pack::readInstrument`** turns each pack-relative path into a zip-container sample whose
  fingerprint is the pack's; an SF2 inside a pack is extracted to the cache and read from there.
  `pack::unpack` writes every entry into a folder, where the documents resolve by relative path and
  every file's fingerprint equals the one the pack stored (tested; repacked, every sample entry's
  CRC is the same). `pack::readContents` refuses a manifest that is not `agatepack` JSON or lists no
  document present; a newer `version` is read and noted (`newerVersion`).

## Host session state

**Agate's design** (decided in the M0 integration, so the scaffold's `[state]` tests and the
siblings' shared session code stay as they are):

- **Without embedded samples** (the default), `getStateInformation` writes exactly what the
  scaffold writes today: `myzel::plugin::sessionState::write` of the `AgateState` tree (JUCE binary
  XML; `stateVersion`, the `PARAM` children, the `UI` child, `../plugin/NOTES.md`, *State*). Its
  `Instrument` child holds the document as two properties: `document`, the `.agate` JSON text, and
  `documentPath`, the absolute path of the `.agate` it was last loaded from or saved to (the base
  for relative paths, *Relink*). One serialiser (the JSON one) serves files, presets, A/B and
  sessions; the `globals` in that text are not read back from a session (the `PARAM` children
  are the session's truth).
- **With embedded samples**, the blob is a stored zip in memory (it starts `PK\x03\x04`, which no
  binary XML blob does) with these entries in this order:

| Entry | Contents |
|---|---|
| `session.xml` | the blob above, unchanged |
| `manifest.json` | `{"format": "agate-session", "version": 1, "samples": [{ "entry", "id", "xxh64" }]}` |
| `samples/<xxh64>-<file name>` | each sample's file bytes, stored |

  `setStateInformation` reads either form by its first four bytes. Embedded samples stay binary:
  base64 inside the XML would add a third and need one more copy in memory.
- **Embedding** is the instrument's setting `embedSamplesInSession` (off by default, `PLAN.md`).
  Embedded samples are written on load to `<user cache>/Myzel Audio/Agate/embedded/<xxh64>-<name>`
  (once per fingerprint) and play from there through the normal streaming path; the document's
  `path` and `absolutePath` stay as they were, so turning embedding off later still finds the
  originals.
- **CLAP `state-context`:** the plan wanted project saves to embed and preset saves not.
  clap-juce-extensions at the pinned commit implements `clap_plugin_state` only (`stateSave`,
  `stateLoad`) and no `state-context` (**source**), so Agate cannot tell the two apart in any
  format. The setting therefore applies to every state save; the manual says so. If a later
  wrapper adds the extension, preset saves skip the samples. CLAP's draft `resource-directory`
  (a host-provided folder for a plugin's files, `clap/ext/draft/resource-directory.h`) would let
  embedded samples live beside the project instead of inside the state; the wrapper does not
  implement it either (**source**: no match in its sources), so it is a later route, not v1.
- **Size and time:** hosts call `getStateInformation` for project saves and, in some hosts, more
  often (**not verified** per host). With embedding on, Agate keeps the bytes of the sample entries
  cached in memory between calls (rebuilt when the sample set changes), so a save costs one copy
  plus the document. LV2 stores the state base64-encoded in an `atom:String` (**source**: JUCE's
  LV2 wrapper), i.e. 4/3 of the size inside the host's state file: the UI warns when the embedded
  total exceeds 512 MiB (**Agate's design**, provisional; measured in M3 in Ardour, Bitwig, Reaper).
- **LV2 paths (`PLAN.md`, *Open* 6):** JUCE 9.0.5's LV2 wrapper never calls `state:mapPath`
  (**source**: no `mapPath` in the client), so LV2 sessions carry absolute paths like the other
  formats and the fingerprint relink covers moved sessions. *Open* 6 is answered: no `mapPath`.
- **The latched key switch** (`voice.keySwitch.latched`) is saved with the instrument: a save
  (`getStateInformation`, an `.agate` file) writes the switch the engine plays, read lock-free from
  the engine, into the document it writes. The session's `Instrument` child itself is not rewritten
  when a key switch is pressed; `getStateInformation` writes the latch into the copy it returns
  (`../plugin/NOTES.md`, *State*). Restoring hands it to the engine with the snapshot
  (`../dsp/engine/NOTES.md`, *The latch across loads*).
- **Versions:** `stateVersion` covers the `PARAM` children only; the document carries its own
  `version` and `minReaderVersion` (*Compatibility*), so a session from a newer Agate re-saved by an
  older one keeps its document verbatim and the newer reader still sees the document's version.
- **API (M1):** `session::store (instrument, documentFile)` gives the two properties;
  `session::restore (document, documentPath)` parses them (`SessionDocument.h`). `src/formats` never
  touches the `ValueTree`: the processor copies the properties in and out of its `Instrument` child
  (property names `document`, `documentPath`, frozen), calls `stampGenerator` before a store, and
  ignores the restored `globals`. A refused document leaves both the current instrument and the
  child's text as they were, so a session from a newer Agate survives a load and save in an older one.
- **Restore** runs on the message thread: parse, resolve samples (*Relink*, on a background job),
  hand the built instrument to the engine through the engine's document swap; the audio thread
  never parses or waits. A state that fails to parse leaves the current instrument as it is and
  shows the error; a state from Agate's own future version follows *Compatibility*.

**As built (M3)** (`SessionDocument.h`, the processor's `getStateInformation` and
`setStateInformation`):

- **Saving:** the plain blob is written as before; when the document says `embedSamplesInSession`
  it becomes `session.xml` of the container. `session::Embedder` holds each sample's bytes and CRC
  by entry name between saves (read again when the file's size or modification time changes, and
  checked against the fingerprint), so a second save copies only. The locations are the host's when
  they are the document's samples, else `locateSamples` runs in the call. A sample the document
  holds without a fingerprint gets the found file's in the copy saved (an embedded copy is found by
  it). A container that cannot be written (over the zip limits) leaves the plain blob: the session
  keeps its references, never a partial container.
- **Entry names** `samples/<xxh64>-<file name>`; a sample already playing from the embedded cache
  keeps its plain name, so load → save gives the same bytes (tested).
- **Loading:** a blob starting `PK\x03\x04` goes to `session::readEmbedded`. A damaged directory,
  `session.xml` or `manifest.json` (CRC, sizes, names, the `format`) refuses the whole state: the
  instrument stays as it is and `AgateProcessor::lastStateReport()` says why. A damaged sample entry
  (CRC, or the XXH64 of its bytes) is left out and reported `notRestored`; the rest loads and that
  sample relinks like a missing one. The samples are written to the embedded cache in the call
  (provisional; rejected: a worker, since the host's data is valid only during the call and a copy
  would double the memory); a cache file with the right fingerprint is reused. The plain form is
  refused when the length JUCE writes before the XML exceeds the bytes given: JUCE's XML reader
  takes a text cut short at its closing tags for whole (**measured**: a blob cut 10 bytes before
  its end loaded as a complete state before this check).
- `AgateProcessor::embeddedSampleBytes()` gives the held total for the UI's 512 MiB warning (M4).
- **The flag is found however the document is spaced** (the M3 review): `wantsEmbedding` looks at
  each `"embedSamplesInSession"` for optional whitespace, `:`, whitespace and `true`, and only then
  parses the document to confirm; a compact `"embedSamplesInSession":true` (another writer, a
  minifier) was read as off and the session saved without its samples. The scan keeps the save of
  a document without the flag free of a parse.
- **What a save leaves out is reported** (Settled 56): `embeddedSamplesOf` adds a `notEmbedded`
  item (an error) per sample missing or changed at its path, and `AgateProcessor::lastSaveReport()`
  holds the last `getStateInformation`'s items for the M4 warning; the save itself still goes ahead
  with the samples it has (the host is saving a project; refusing would lose the whole state).
  Rejected: failing the save, or a silent omission (the review's case: a session that seemed
  self-contained, opened on another machine with a sample silent).
- **A/B slots are not embedded** (Settled 57): the slot not shown is held as its document text in
  the `UI` child, and its samples are whatever the current instrument's embedding covers; a slot
  with samples of its own relinks like any document. The M4 A/B control says so in its tooltip.
  Rejected: embedding both slots' samples (doubles a save for a comparison aid).
- **Measured** (`AgateTests "[gate11]"`, 2026-12-19): three 48 kHz stereo WAVs of 1,500,312 bytes
  give a 1,515,954-byte container (+1.04 %, almost all of it the 14.6 kB `session.xml`; the bound
  is 1 % + 4 kB = 1,519,411); without embedding the blob is 14,607 bytes for an 8,025-byte document
  (bound 16,217).

## Relink

When a sample does not resolve, the instrument still loads: the zones that use it are silent and
marked, the document keeps the original references, and re-saving never loses them (`PLAN.md`).
Resolution runs on a background thread, cancellable, results applied on the message thread
(**Agate's design**):

1. **Candidates in order**, each accepted only if `size` and `xxh64` match:
   a. `path` relative to the document's folder (`documentPath`'s folder for a session);
   b. `absolutePath`;
   c. `absolutePath` with each remembered **prefix remap** applied (step 4);
   d. `path` relative to each remembered relink folder.
2. **Search** the folders the user chose (the relink dialog) and the browser's places: list each
   tree once (names and sizes only, `juce::RangedDirectoryIterator`, no file opened), then for
   each missing sample:
   - same name (case-insensitive) and same size → hash → accept on match;
   - same size, any name → hash → accept on match (a renamed file), noted in the report;
   - same name, different size or hash → offered as a candidate, never taken silently (the file
     changed: re-recorded, trimmed, re-encoded).
3. **One answer fixes all:** a found sample fixes every zone that refers to it (the sample table).
4. **Learn the move:** from each accepted pair, the longest common suffix of the old and new paths
   gives a prefix remap (`/old/lib/Strings/` → `/media/disk/lib/Strings/`), tried first for every
   other missing sample before any search; remaps and relink folders are remembered in
   `UserSettings` (never in the session).
5. **Changed files:** a name-and-path match with a different fingerprint is shown as *changed*;
   the user may accept it (the fingerprint is then updated on the next save).
6. **Costs (to measure in M3):** listing 10,000 files ≤ 2 s from an SSD; one fingerprint is two
   64 KiB reads.

M1 builds steps 1a and 1b (`SampleFiles.h`: `locateSamples`, `markMissingZones`,
`rebaseSamplePaths`): a sample saved without a fingerprint takes the first candidate that exists;
a candidate with another fingerprint is *changed* (zones marked, never played); before a save the
found samples' `path` becomes relative to the new document folder (kept as it was when no relative
path exists, across Windows drives) with `absolutePath` and the fingerprint refreshed. Steps 1c–5
are M3's.

**As built (M3)** (`Relink.h`, `SampleFiles.h`):

- `locateSamples (instrument, documentFile)` runs 1a–1d and then the embedded cache (the exact
  `<xxh64>-<name>`, then any `<xxh64>-*` with a matching fingerprint) over `relink::userPlaces()`;
  an overload takes the places explicitly. Remaps apply to `absolutePath`, relink folders to a
  relative `path`.
- **Memory:** `<user app data>/Myzel Audio/Agate/Relink.json` (`{"format": "agate-relink",
  "version": 1, "remaps", "folders"}`), newest first, 64 of each (provisional: M4's `UserSettings`
  may take it over).
- **Step 4:** the trailing folders both paths share are dropped from both, which gives the
  shortest remap: `/old/lib/Strings/a.wav` found at `/media/disk/lib/Strings/a.wav` teaches `/old/`
  → `/media/disk/` (provisional; rejected: the example above, which keeps `lib/Strings/` and so fixes
  only that one folder). A file found in its own folder teaches nothing. A remap's prefix matches
  case-insensitively on Windows and macOS, as their file systems do (`relink::pathStartsWith`; the
  M3 review: `C:\Users\Me\Lib\` did not match a remembered `c:\users\me\lib\`), and exactly on Linux.
- **`relink::search`** (steps 2 to 5): the learnt and remembered remaps first, then one listing of
  the chosen folders; per sample, same name (case-insensitive) and size → XXH64, then same size
  under any name → XXH64 (`renamed`, info); a same-name file with another size or hash becomes an
  `Offer` (`changedFile`), never taken; `acceptChanged` takes it on the user's word. `relink::Job`
  runs a search on its own thread, cancellable; `done` runs on that thread and the caller posts it.
  A shared `relink::Progress` (M5, for the editor's dialog) counts the files listed, then the
  samples checked of those to check, in atomics the message thread reads (`fraction()`: 0.05
  while listing, then 0.1 to 1); `InstrumentBuilder::relink` hands it to the operation's progress.
- **Gate 11 relocation as built** (`AgateTests_formats "[gate11]"`, 24 samples in nested folders,
  Linux only): (a) 24/24 by relative path; (b) 24/24 by fingerprint, one remap learnt, and after
  `remember` the next load resolves without a search; (c) 24/24 renamed, by size and hash;
  (d) the replaced file marked *changed*, offered, not used; (e) the zones marked, the reference
  unchanged after a re-save elsewhere. The session stores `documentPath` absolute, so a moved
  *session* folder resolves by (b); (a) holds for a moved `.agate` with its samples, tested at the
  document level, which is what the session carries.
- **Measured:** listing 10,000 empty files in 200 folders took 0.018 to 0.024 s (load average 5.2 to
  8.0, under `/tmp` on the SSD), against ≤ 2 s.

## Import

Every importer runs on a background thread, never touches the audio thread, and returns an Agate
document plus a **load report**: `{ format, file, groups, zones, items: [{ "severity", "code",
"what", "where", "count", "message" }] }`, `severity` ∈ `info approximated unsupported error`,
`what` the opcode, generator, element or attribute, `where` a file and line (SFZ), a preset and
zone (SF2) or an element path (XML). Items are grouped by `what` with a count, so a 20,000-region
file with one unsupported opcode yields one line. Nothing unknown is dropped without a line
(`PLAN.md`). The report shows in the status line (a count) and a panel; `meta.importedFrom`
records the source and its fingerprint.

### The entry point (M3 integration)

`Import.{h,cpp}` is the one way in, used by the processor's load (`InstrumentHost::loadFile`), the
presets kit (`../plugin/Presets.cpp`), the browser's Load and preview, and a drop of one instrument
file (`../plugin/OPERATIONS.md`, *Loads, relink and the browser*):

- `sniffInstrumentFormat (file)` tells the format by **content first, the name second** (**Agate's
  design**): a folder holding `multisample.xml` is a `.multisample`; of the first 4 KiB, `RIFF…sfbk`
  is a SoundFont (any other RIFF is audio), a zip is told by its directory (`manifest.json` a pack,
  `multisample.xml` a `.multisample`, any `.dspreset` a library), `FORM`, `fLaC` and `OggS` are
  audio, and a text by its first markers (`{` with `agate`, `<DecentSampler`, `<multisample`, an SFZ
  header). A text no marker tells keeps its name's format, and the importer reports what it holds.
  So a SoundFont named `.sfz` opens as a SoundFont, and a WAV named `.sf2` is no instrument.
  Rejected: the extension alone (a renamed or mislabelled file fails with a parse error that names
  the wrong format).
- `listInstruments (file)`: the instruments of a file of several, each with the `item` the importer
  takes: an SF2 or SF3 preset's phdr record index, in `readSoundFontBank`'s order (bank, program,
  stable); a library's `.dspreset` entry, natural order; a pack's document entry. A file of one
  instrument lists one with an empty item. The browser's bounded header walk
  (`BrowserInfo`, *Browser back end*) gives the same items in the same order; a test holds the two
  together (`AgateTests "[import][browser]"`).
- `importInstrument (file, item)`: the importer for the sniffed format; an empty item takes a file's
  first instrument. `item` for a SoundFont is digits only (at most six), anything else is refused.
- **SoundFont samples are read where they sit in the bank** by the stream's `FileReaderSource`
  itself (`SampleContainer::sf2`), so the store, the host, the preview and the gate rigs all read
  them with no wrapper of their own. Rejected: wrapping each reader site with
  `makeSoundFontReaderSource` (kept for tests that read one sample alone).
- **An import is never overwritten**: its session document is the converted Agate document with the
  source file as its path (relative sample paths resolve against it), and the presets' Save refuses
  to write over it; *Save as* gives it a `.agate`.
- **SFZ `set_ccN`** becomes the CC a load starts from: the host keeps the import's values
  (`sfzInitialCcValues`, × 127, rounded) in the snapshot with a load counter, and the engine applies
  them as controller events when the counter changes, on the channel the MPE layout leaves for
  global controllers. An edit never sends them again (the player's CC stays). Rejected: the processor
  injecting CC events into the next block (late by a block and not deterministic offline).

**Partitioning (Agate's design):** Agate keeps envelopes, filters and LFOs per instrument with
offsets per group, and choke classes and rules per group. When regions or zones of one source
group differ in a setting that is group-level in Agate, the importer splits them into one Agate
group per distinct combination, named `<group> · 2`, `· 3`, and reports the split. Instrument-level
values are taken from the most common value; groups that differ get offsets.

### SFZ

Spec: sfzformat.com (the site's `syntax.yml`, CC0, **source**). Scope: SFZ v1, the common v2
opcodes, and the ARIA extensions that free libraries use. A survey of nine CC0 libraries from the
sfzinstruments organisation (**measured**: 1,212 `.sfz`/`.sfzh` files, 20,026 regions; opcode
names counted after normalising numeric parts) found `#include` (3,509) and `#define` (815) in
use, `<master>` (1,814) and `<curve>` (149) headers, and per-region CC modulation in up to five of
the nine (`tune_ccN` five, `ampeg_*_onccN` four, `amplitude_ccN` three, `offset_ccN` two);
`amp_velcurve_N` in seven; `note_polyphony` in two (Osiris Piano, Virtuosity Drums); v2 LFOs and
EGs (`lfoN_*`, `egN_*`) in none. The mapping below covers every opcode the survey found.

**Parsing** (**source**: sfizz `Parser.cpp`; the spec does not say where a value ends):

- `//` to the end of the line and `/* … */` are comments, also directly after a value.
- A value runs to the end of the line and stops before a header `<…>`, before whitespace followed
  by `#define`/`#include`, and before whitespace followed by an identifier and `=`; trailing
  whitespace is trimmed. So `sample=My Piano C4.wav lokey=60` reads the file name with spaces.
- `#define $NAME value`: the value is the first word (ARIA's rule as sfizz implements it). `$`
  expansion applies to opcode names and values, taking the shortest defined name that matches;
  definitions apply from their line on, in file order through includes.
- `#include "path"`: pasted in place, the path relative to the **top-level** `.sfz`'s folder (the
  `#include` page), quotes required; nesting allowed, a file already on the include stack is
  refused (recursion), depth ≤ 32, a missing file is an `error` item and parsing continues.
- `default_path` (under `<control>`) is prefixed to every following `sample` value; a new
  `<control>` resets it (ARIA, the documented behaviour). `\` in paths becomes `/` (CC0 libraries
  write `Common\Banjo_Common - D#3.wav`, **measured**: `ganjo.sfz`).
- Note names (`c4`, `C#4`, `db4`, case-insensitive) → C4 = 60, octaves −1 … 9.
- **Inheritance:** `<global>` → `<master>` → `<group>` → `<region>`, the lowest level wins. A new
  `<global>` clears master and group settings, a new `<master>` clears group settings, a new
  `<group>` clears the previous group's. `<control>` holds `#define`, `default_path`,
  `note_offset`, `octave_offset`, `label_ccN`, `set_ccN`.
- **`note_offset` and `octave_offset`** add `12·octave_offset + note_offset` to every key-domain
  value: key ranges, `pitch_keycenter`, keyswitches (`sw_last`, `sw_down`, `sw_up`,
  `sw_previous`, `sw_lokey`/`sw_hikey`, `sw_default`) and key crossfade ranges (**source**: the
  spec's example, "C4 will be MIDI note 48", and sfizz's `Region::offsetAllKeys`).
- Headers `<curve>` build the curve table (`curve_index`, `vNNN`, linear interpolation between
  given points; defaults `v000=0`, `v127=1`; ARIA's built-in curves 0–6 are predefined,
  **source**: `<curve>` page). `<effect>` and `<midi>` are `unsupported` (Agate has no effects).
  `<sample>` (embedded base64 data) is `unsupported`.
- Aliases (`syntax.yml`'s `alias` lists: `loopmode`, `loopstart`, `polyphony_group`, `tune_ccN` →
  `pitch_onccN`, `gain_random`, …) resolve to their opcode before mapping.

**Mapping** (target fields as in the schema; `N` a CC number):

| SFZ opcodes | Agate | Notes |
|---|---|---|
| `sample` | sample table entry | `*sine`, `*saw`, `*silence` and other `*` generators: `unsupported` (Agate plays files); `*silence` regions are kept as zones with no sample when they carry `group`/`off_by` (they still choke) |
| `key`, `lokey`, `hikey`, `lovel`, `hivel`, `pitch_keycenter` | `key.lo/hi/root`, `velocity` | `key=K` sets lo, hi and root; root default 60; `pitch_keycenter=sample` reads the file's `smpl` unity note (default 0 when absent, **source**) |
| `tune`, `transpose`, `pitch_keytrack` | `fineTune` (cents, any range, also ARIA's ±2400), `key.root` shifted by −transpose, `pitchTrack` = cents/100 | `group_tune`, `master_tune`, `global_tune` add |
| `volume`, `amplitude`, `group_volume`, `master_volume`, `global_volume` and the `*_amplitude` forms, `pan`, `width`, `position`, `amp_keytrack`, `amp_keycenter` | `level`, `pan`, `keyLevel` | `amplitude` % → dB (20·log10); `width`/`position` (stereo image): `approximated` by pan when `width` = 0 or 100, otherwise `unsupported` |
| `amp_veltrack`, `amp_velcurve_N` | `voice.velocityCurve` (breakpoints, or a group's own curve via partitioning) | `amp_veltrack=100` = `square`; other values blend toward 1 (**source**: gain formula on the `amp_veltrack` page) |
| `offset`, `end`, `count`, `direction` | `start`, `end + 1`, `oneShot`, `reverse` | `end=-1`: a zone that never sounds but chokes (kept, no sample); `count` > 1 `unsupported` (plays once); `offset_random` → slot `random → sampleStart`; `offset_mode=percent` (ARIA) converted with the file length |
| `loop_mode`, `loop_type`, `loop_start`, `loop_end`, `loop_crossfade` | `loop` | `no_loop` → off; `one_shot` → `oneShot`; `loop_continuous` → forward, loop through release; `loop_sustain` → forward + `playToEndOnRelease`; absent → the file's own loop (`smpl`) if any, else off (**source**: `loop_mode` page); `loop_type` `backward` → reverse, `alternate` → alternate; `loop_crossfade` s → frames; `loop_count`, `loop_tune`: `unsupported` |
| `trigger` | `rules.trigger` | `release` → release; `release_key` → release + `releaseIgnoresSustain`; `first`, `legato` as named; release regions play as one-shots (**source**: `trigger` page) |
| `rt_decay`, `rt_dead` | `rules.releaseDecay` (dB/s); `rt_dead=on` → release plays without a prior attack | `rt_decayN` (ARIA): `approximated` by the first segment |
| `seq_length`, `seq_position` | zone `roundRobin` | default length 1 = none; `seq_length=0` treated as 1 (**source**: Cakewalk behaviour on the page) |
| `lorand`, `hirand` | zone `random` | |
| `sw_lokey`, `sw_hikey`, `sw_last`, `sw_down`, `sw_up`, `sw_previous`, `sw_default`, `sw_lolast`/`sw_hilast`, `sw_label` | `voice.keySwitch`, group `rules.keySwitch` (`last`, `down`, `up`, `previous`), labels into the group name | regions with different switches go to different groups (partitioning) |
| `sw_vel` | `unsupported` | |
| `lochan`/`hichan`, `loccN`/`hiccN`, `lobend`/`hibend`, `lobpm`/`hibpm`, `lochanaft`/`hichanaft`, `lopolyaft`/`hipolyaft`, `loprog`/`hiprog` | `rules.channel`, `rules.cc`, `rules.bend`, `rules.tempo`; aftertouch and program ranges `unsupported` | |
| `on_loccN`/`on_hiccN` (CC-triggered regions, e.g. pedal noises) | `unsupported` in v1 | none of the surveyed CC0 libraries uses them (**measured**); the Salamander SFZ port's pedal noise probably does (**not verified**): reported, the rest of the instrument plays |
| `xfin_*`, `xfout_*` (key, vel, cc), `xf_keycurve`, `xf_velcurve`, `xf_cccurve` | zone `xfade`, group `xfadeCurve` (`gain` → `linearGain`, `power` → `equalPower`) | |
| `group`, `off_by`, `off_mode`, `off_time` | group `choke` | `group=0` with `off_by=0` means no choke (the documented common behaviour); `off_mode=fast` → `fade: 0.006` (6 ms, **source**: ARIA's time on the `off_mode` page), `normal` → `"release"`, `time` → `off_time` |
| `polyphony`, `note_polyphony`, `note_selfmask` | `voiceLimit`, `notePolyphony` | `polyphony=legato_*`: `approximated` by `globals.polyMode = legato` when the whole instrument uses it |
| `output` | `output` (0 → Main, 1–8 → aux, above → Main + report) | |
| `ampeg_delay/start/attack/hold/decay/sustain/release`, `ampeg_*_shape` (ARIA), `ampeg_vel2*` | `globals.ampAttack` … `ampRelease` and `env1` (delay, hold; `start` → `unsupported` unless 0), curves from the shapes (`approximated`), `vel2*` → slots `velocity → env1.<stage>` | `ampeg_sustain` % stays % in `globals` |
| `fileg_*`, `fileg_depth`; `pitcheg_*`, `pitcheg_depth` | `env2` with a slot `env2 → filter1.cutoff` (semitones = cents/100); `env3` with `env3 → pitch` (semitones = cents/100) | |
| `fillfo_*`, `pitchlfo_*`, `amplfo_*` (v1) | `lfo1` (filter), `lfo2` (pitch), `lfo3` (amplitude), triangle waves, slots to the targets | `*_depthccN`, `*_freqccN` → slots with the LFO's depth/rate as target and the CC as Via |
| `cutoff`, `cutoff2`, `resonance`, `resonance2`, `fil_type`, `fil2_type`, `fil_keytrack`, `fil_keycenter`, `fil_veltrack` | `filter1`, `filter2` (serial), cutoff and resonance of the most common region into `globals`, the rest as group offsets, `keyTrack` = cents/100, `fil_veltrack` → slot `velocity → filterN.cutoff` | `lpf_1p`, `hpf_1p` → 12 dB `approximated`; `lpf_2p`, `lpf_2p_sv` → lowpass 12; `lpf_4p` → 24; `lpf_6p` → 24 `approximated`; `hpf_*` likewise; `bpf_*` → bandpass; `brf_*` → notch; `pkf_2p` → peak; `apf_1p`, `comb`, `pink`, `lsh`, `hsh`, `peq` → `unsupported`; no `cutoff` = filter off (**source**: default "filter disable") |
| `eqN_*` | `unsupported` (no per-voice EQ in v1) | |
| `bend_up`, `bend_down`, `bend_step` | `voice.bendUp/Down` (cents/100) | different per region: `approximated` by the most common |
| `*_onccN`, `*_ccN`, `*_curveccN`, `*_smoothccN`, `*_stepccN` (for `amplitude`, `volume`, `pan`, `pitch`/`tune`, `cutoff`, `cutoff2`, `resonance`, `offset`, `delay`, `ampeg_*`) | matrix slots `cc → target`, `amount` converted (cents → semitones, % → `amp.level` with an inverted source, dB → `amp.volume`, seconds → octaves at the base time), `curve` from the `<curve>` table, `scope` the Agate group | `*_smoothccN`, `*_stepccN`: `approximated` (the engine smooths CCs its own way); `delay` and `delay_ccN`: `unsupported` |
| `set_ccN`, `label_ccN`, `label_keyN` | the CC's initial value for the import (kept in `extensions.sfz.setCc` and applied to the engine's CC state on load); labels: when a CC drives slots, the first eight distinct CCs become the macros (`macro` source replaces `cc`, the label names the macro), the rest stay CCs | `approximated`: the host then automates the macro, not the CC |
| `hint_*`, `sample_quality`, `load_*`, `image`, `md5`, `global_label`, … (instrument and engine hints) | ignored, `info` | |
| everything else (v2 `lfoN_*`, `egN_*`, `varNN_*`, `noise_*`, `waveguide`, wavetable opcodes, `effectN`, `*_random` other than mapped) | `unsupported`, listed | |

**As built (M3)** (`SfzParser.{h,cpp}`, `SfzImport.{h,cpp}`, `SfzSpecOpcodes.inc`; tests
`tests/formats/Sfz*Tests.cpp`). Entry points: `importSfz (file, options)` and `importSfzText (text,
file, options)`, both returning `DocumentRead`; `sfzInitialCcValues (instrument)` gives the
processor the `set_ccN` values of CCs that stayed CCs. **Agate's design** throughout, each with the
alternative not taken:

- **Two layers.** `sfz::parse` turns text into definitions (name, value, file, line), scopes
  and regions (each region the list of definitions in force after inheritance), curves and text
  items; the mapper reads only that. Rejected: mapping while lexing (inheritance and `#define`
  order make one pass fragile).
- **Classification from the spec.** `tools/formats/sfz_spec_opcodes.py` turns sfzformat's
  `syntax.yml` (commit 60f8abbe) into `SfzSpecOpcodes.inc`: every opcode name, alias and
  modulation form with digits normalised to `N`, and its canonical name. An opcode Agate maps is in
  the importer's own table; one the spec knows and Agate does not is `unsupported`; `hint_*`,
  `load_*`, `sample_quality`, `region_label`, `*_label` without a use and the like are `ignored`
  (info); a name the spec does not know is `unknownKey`. So every opcode yields exactly one item
  kind, counted by distinct definitions (`[report]` checks the feature file against its list).
  Rejected: a hand list of unsupported opcodes (it would miss the long tail the survey found).
- **Limits** (set ten times above the largest committed kit, Virtuosity's `02-full-kit`: 677
  includes, 1.01 MB, 8,902 regions, 182,166 inherited definitions; Settled 51): include depth 32,
  **16,384 includes** read, **16 MiB** of text with includes, a 64 KiB value after `$` expansion,
  **all `$` expansion together at most 4 × the text read + 16 KiB**, **131,072 regions**, and
  **2 Mi** inherited definitions over all regions (a long header above many short regions otherwise
  grows as their product): beyond each, an `error` item and the rest is dropped. Each header level
  indexes its opcodes by name, so a long group costs linear time. The M3 review found the earlier
  caps (64 MiB, 10⁶ regions, 4 Mi, no include count, no expansion total) let one small file reach
  gigabytes: a 9-level fan-out of 8 includes each reads 8⁹ files of a few bytes, and sixteen doubling
  `#define`s used 2,000 times expand a 30 kB file to 128 MB. Both are tests now (`[sfz][fuzz]`):
  the fan-out stops at the include cap with 176 × the text read allocated (bound 256 × + 64 KiB),
  the defines at 131 kB expanded for 30 kB of text. Rejected: a byte budget alone (a fan-out of empty
  files costs per include, not per byte).
- **Pitch.** `tune` + `transpose` (+ `group_tune` …) at 100 % key tracking fold into the root
  (whole semitones) and `fineTune` (the rest, within ±50 cents); at other tracking they become a
  `constant → pitch` slot. Rejected: always a slot (it uses one of the 24 for most libraries).
- **Levels.** `amp_keytrack` is about `amp_keycenter`, default 60; Agate's `keyLevel` is about the
  root, so the zone level takes `track × (root − center)`. Rejected: ignoring the centre (wrong by
  up to tens of dB at the ends of a range).
- **Velocity.** Gain at velocity v is `1 − t·(1 − c(v))` with `t` = `amp_veltrack`/100 and `c` the
  `amp_velcurve_N` points (0 at 0, 1 at 127 by default) or `(v/127)²`, written as breakpoints at
  1–127, collinear points removed; the most common curve is the instrument's (`perInstrument` item
  when regions differ). Rejected: a per-group curve by partitioning (the engine holds one curve).
- **Per-instrument settings** (envelopes 1–3, filters, LFO rates, bend, the key-switch range): the
  most common value over regions; envelope times and sustains, cutoffs and resonances that differ
  become zone offsets; a region without a filter under a filtered instrument gets +120 semitones of
  cutoff (`perInstrument` item). Filter types, LFO rates and bend that differ are reported.
- **Choke.** SFZ group numbers that some `off_by` names become choke classes in order of first
  `off_by` (at most 32; beyond, `dropped off_by`); a `group=N` nobody turns off needs no class. A
  zone with no sample (`*silence`, `end=-1`) whose choke numbers got no class is left out (`dropped
  silent zone`): the full Virtuosity kit names 78 `off_by` numbers.
- **Groups.** Regions of one SFZ scope that differ in a group-level setting (rules, choke, voices,
  crossfade curve and source, CC slots, `sw_label`) split into Agate groups, named label ›
  `sw_label` › "Group N" with " · n", reported `split`. Slots every group shares are unscoped, the
  rest scoped per group, at most 24.
- **Macros.** The first eight CCs that only drive slots (not 1, 7, 10, 11, 64, 66, 67, nor a rule
  or crossfade CC) become macros, CCs with a `label_ccN` first, named by the label or "CC N" and
  set from `set_ccN`. The other CCs' `set_ccN` go to `extensions.sfz` as `{"setCc":{"N":value}}`.
  Rejected: every CC a macro (eight is the engine's count).
- **CC crossfades** set the group's crossfade source to that CC and use the velocity fields for its
  range (the engine's convention); `xfin_*` with lo l, hi h become lo = l + 1 and a width h − l − 1.
- **Samples** are read for their header only (`readSfzSampleHeader`: length, rate, channels, the
  `smpl` unity note and first loop, loop end + 1), once per path; a missing file is a
  `missingSample` error and the zone keeps its reference. The sample table holds the path as
  written (with `default_path`, `\` → `/`) and the absolute path.
- **IDs** come from a `juce::Random` seeded with the text's XXH64: the same file loads the same
  instrument.
- **Not mapped although listed above:** `polyphony=legato_*` (no such value seen; reported as an
  unknown value); `offset_mode=percent` without a readable file is taken in frames (reported).
- **Not verified:** the shapes of ARIA's built-in curves 4–6 (taken as x², sin and cos quarter
  waves: **inference**); ARIA's `*_shape` law (mapped to the engine's curve as −shape/10,
  `approximated`); how another player renders any of the exported files (no SFZ player here;
  sfizz is not installed).

### SF2 and SF3

Spec: *SoundFont Technical Specification 2.04* (**source**, sections as listed). SF3 is not part
of it: FluidSynth reads it as a non-standard extension from MuseScore's sftools (**source**).
Code: `SoundFont.h` (listing and import), `SoundFontReader.h` (the samples in place).

**Structure:** `RIFF sfbk` with `LIST INFO` (`ifil` version, names, copyright `ICOP`), `LIST sdta`
(`smpl` 16-bit little-endian mono data; `sm24` the low bytes for 24-bit, read when `ifil` is 2.04 or
a later 2.x), `LIST pdta` (`phdr`, `pbag`, `pmod`, `pgen`, `inst`, `ibag`, `imod`, `igen`, `shdr`;
each list ends in a terminal record). The top `RIFF` size is taken as at most the file's length; a
child chunk that runs past its parent, a `pdta` chunk whose size is not a multiple of its record
size (38, 4, 10, 4, 22, 4, 10, 4, 46 bytes), a missing `pdta` chunk, or bag and generator indices
that are not monotonic or point past their lists refuse the file ("damaged SoundFont: …"); an
unknown chunk is skipped (§10.2) and listed (`unknownChunk`, `info`); `INFO` above 1 MiB is refused. `sdta` is never
read at import: its headers give the sample data's offsets, and each sample is read by the player.

**Listing (Gate 13):** `formats::readSoundFontBank (file)` reads the RIFF headers, `INFO` and `phdr`
only: `{ version, name, engineer, copyright, comment, presets: [{ index, bank, program, name }] }`,
sorted by bank then program, for the browser's `bank:program Name` entries.

**What one import makes (Agate's design):** `formats::importSoundFont (file, presetIndex)` makes
one Agate instrument of one **preset** (the browser lists an `.sf2`'s presets as entries inside the
file). Each preset zone becomes an Agate group (named after its SF2 instrument), and each instrument
zone that intersects the preset zone's key and velocity ranges becomes a zone (empty intersections
are dropped, `emptyZone`). A preset zone's instrument zones with different exclusive classes or
different modulation (*Modulators* below) partition into groups `<name> · 2` … (`partitioned`).
Instrument-level values (envelopes, filter, LFOs) are the most common across the zones; the rest
are zone offsets. `meta`: `INAM` → name (else the preset's), `IENG` → author, `ICMT` →
description, `ICOP` → licence attribution, `importedFrom` `sf2` or `sf3` with the file's
fingerprint. IDs are drawn from a generator seeded with the file's XXH64 and the preset index, so an
import is deterministic apart from its date.

**Generator values** (§9.4, §8.5): start from the defaults (§8.1.3), replace by the instrument's
global zone, then by the local zone (absolute values); preset global then local zone replace each
other at preset level, and the preset value is **added** to the instrument value for value
generators; the sum is clamped to the generator's range and reported (`outOfRange`; FluidR3 sums
`scaleTuning` below 0 in 13 presets, `initialAttenuation` below 0 in 3, and `initialFilterFc` above 13500 cents in 9); key and velocity ranges
**intersect**; generators illegal at preset level (§8.5: the sample offsets, `keynum`, `velocity`,
`sampleModes`, `exclusiveClass`, `overridingRootKey`) are ignored there (`ignoredAtPresetLevel`).
An instrument zone after the first without `sampleID` is ignored (`ignoredZone`, §7.9).

**Units:** timecents *tc* → seconds 2^(tc/1200), −32768 → 0; absolute cents *c* → Hz
8.176·2^(c/1200); 0.1 % units ÷ 1000. Centibels follow FluidSynth (*FluidSynth measurements*
below), not the specification's ÷ 10.

| Generator (number) | Agate |
|---|---|
| `keyRange` (43), `velRange` (44) | `key.lo/hi`, `velocity` (intersected; velocity 0 → 1) |
| `overridingRootKey` (58), else `shdr.byOriginalPitch` | `key.root`; 255 and 128–254 mean 60 (§7.10) |
| `coarseTune` (51), `fineTune` (52), `shdr.chPitchCorrection` | cents = 100·coarse + fine + correction; whole steps of `100·pitchTrack` cents move the root so `fineTune` stays within ±100; a one-key zone with `scaleTuning` 0 carries its tuning in a tracked root (tracking makes no difference on one key); beyond what the root can carry (the root would leave 0–127) the cents clamp (`clamped`) |
| `scaleTuning` (56) | `pitchTrack` = value/100 (0–2; above clamps, `clamped`) |
| `startAddrsOffset` (0), `startAddrsCoarseOffset` (4), `endAddrsOffset` (1), `endAddrsCoarseOffset` (12), loop offsets (2, 3, 45, 50) | `start`, `end`, `loop.start/end` = header point + fine + 32768·coarse, relative to `dwStart`; `dwEnd` and `dwEndloop` already point one past (§7.10), so no `+1`; an end at the sample's end is `endOfSample`; `anchor` = `start`; loop points outside the zone or an empty loop play without the loop (`badLoop`) |
| `sampleModes` (54) | 0, 2 → loop off; 1 → forward, loops through release; 3 → forward + `playToEndOnRelease` |
| `initialAttenuation` (48) | `level` = −0.4·value/10 dB (`formats::attenuationScale` = 0.4, FluidSynth's scaling, measured) |
| `pan` (17) | `pan` = value/500, and a level correction for the pan laws (*Pan* below) |
| `delayVolEnv` … `releaseVolEnv` (33–38) | `globals.ampAttack` … `ampRelease` and `env1` delay, hold (*Volume envelope* below) |
| `keynumToVolEnvHold` (39), `keynumToVolEnvDecay` (40), and 31, 32 for the modulation envelope | `approximated` (`keyScaledEnvelope`): evaluated at the zone's centre key, (60 − key)·value timecents added |
| `delayModEnv` … `releaseModEnv` (25–30), `modEnvToPitch` (7), `modEnvToFilterFc` (11) | `env2`, linear segments (curves 0; the decay to a sustain s takes T·(1 − s), the envelope being linear in its value, §8.1.2); slots `env2 → pitch` (cents/100), `env2 → filter1.cutoff` (cents/100) |
| `delayModLFO` (21), `freqModLFO` (22), `modLfoToPitch` (5), `modLfoToFilterFc` (10), `modLfoToVolume` (13) | `lfo1` (triangle, per voice), slots to pitch, cutoff, `amp.volume` (cB × 0.4 / 10, the attenuation scale) |
| `delayVibLFO` (23), `freqVibLFO` (24), `vibLfoToPitch` (6) | `lfo2` (triangle, per voice), slot to pitch; LFO rates and delays differing between zones take the most common (`lfoPerZone`) |
| `initialFilterFc` (8), `initialFilterQ` (9) | `filter1` lowpass 12 dB when any zone filters (Fc < 13500 cents or Q > 0) or modulates the cutoff; zones without a filter get a cutoff offset to 20 kHz (`filterOpen`); resonance r = (Q/10 dB)/29.03 (the engine's 0…1, as SFZ's); the DC drop of half the peak height (§8.1.2, 9) as a level offset −Q/20 dB |
| `exclusiveClass` (57) | group `choke`: classes renumbered 1…32 in order of use, `chokeClass` = `chokedBy` = the class (symmetric); zones of different classes partition |
| `keynum` (46) | `approximated`: `pitchTrack` 0 with the pitch of that key |
| `velocity` (47) | `unsupported` |
| `chorusEffectsSend` (15), `reverbEffectsSend` (16) | ignored, `info` |
| `instrument` (41), `sampleID` (53) | structure |
| unused and reserved (14, 18–20, 42, 49, 55, 59, 60) | ignored, `info` (§8.1) |

**Volume envelope (Agate's design from the FluidSynth renders):** delay and hold as given; the
attack is linear in amplitude (`attackCurve` 0). FluidSynth's decay and release are linear in dB at
96 dB per set time, and its sustain spans 96 dB over 0…1000 cB (0.96 of the specification's
centibels; 1000 cB and above is silence). Agate's segment with curve c is exactly linear in dB from
1 to s = 10^(−S/20) when e^(−κ) = s, κ = c·ln 1001, so:

- a decay to S ≤ 60.01 dB: time T·S/96, `decayCurve` S/60.01, exact;
- a deeper decay (to silence included): ENV 1 decays T·60.01/96 with c = 1 to 1/1001 (−60.01 dB),
  and ENV 3, delayed to that point (delay + attack + hold + the decay), rises linearly over
  T·(S − 60.01)/96 on a slot `env3 → amp.volume` of −(S − 60.01) dB (its release 20 s, so the tail
  stays put while ENV 1 releases); exact in dB until the release;
- the release: T·60.01/96 with c = 1 (the exact slope to −60 dB, then the arrival);
- the decay curve is the instrument's: zones whose sustain needs another curve keep their time
  and level but not the shape (`envelopeCurve`); FluidR3 has one sustain level in most presets.

**Pan:** FluidSynth pans a voice at constant power; Agate's pan keeps the near side at 1 and lowers
the far one by cos(π/2·|p|), so a hard-panned mono zone is 3.01 dB below a centred one in Agate and
equal in FluidSynth, and a hard-panned stereo pair (two FluidSynth voices) is 3.01 dB above a
centred mono voice in FluidSynth and equal to it in Agate. The import adds
−10·log10 ((1 + cos²(π/2·|p|))/2) dB to a mono zone's level and +3.01 dB to a stereo zone's, so the
balance between zones is FluidSynth's (an absolute offset remains: *FluidSynth measurements*).

**Modulators:** the default modulators (§8.4) apply unless a file modulator with the same source,
destination and amount source supersedes them: velocity → attenuation (960 cB, concave) →
`voice.velocityCurve = sf2Concave` (another amount: breakpoints, `velocityCurve`); channel pressure
and CC1 → vibrato depth (50 cents each) → slots `lfo2 → pitch` via `modWheel` and via `aftertouch`
(0 at the via's minimum, 0.5 semitone at its maximum, added to `vibLfoToPitch`); CC7, CC11 →
attenuation and CC10 → pan: the engine's own CC 7, 10, 11 handling; CC91, CC93 → sends: ignored;
pitch wheel → pitch with sensitivity 2 → `voice.bendUp/Down = 2`. **The default velocity → cutoff
modulator (−2400 cents) is not applied**: FluidSynth 2.3.4 does not apply it either (measured: a
filtered zone at velocities 100, 64, 40 loses exactly the velocity curve's −4.20, −11.90, −20.10 dB
and nothing more); FluidR3's 58 instrument modulators all set it to 0. File modulators (`pmod`,
`imod`) map when the source (velocity, key, poly and channel pressure, pitch wheel, CC n) and the
destination (pitch, cutoff, resonance, attenuation, pan, the LFOs' pitch, cutoff and volume
depths) have Agate equivalents: the transform's shape (linear, concave, convex, switch; unipolar or
bipolar; direction) becomes the slot's source breakpoints, the amount source its Via. The rest are
`unsupportedModulator` "<source> → <destination>", counted. Slots are exact per group (`scope`),
one unscoped slot when every group agrees; a group's zones with different slots partition; beyond
24 slots the rest are dropped (`dropped`).

**Samples (decided in M3):** a mono sample is a sample-table entry `{container: sf2, index}` whose
`path` is the bank; a left/right pair (`sfSampleType` 4 and 2 linked through `wSampleLink`) whose
two zones have the same ranges in one instrument becomes one stereo zone (`index` the left, `pair`
the right) with the right sample's pitch generators, as §7.10 requires (`stereoPitch` when the two
differ, `stereoPan` when they are not panned hard left and right); a side without its partner is a
mono zone (`stereoSplit`). ROM samples (bit 15) are `unsupported` (`romSample`); a header outside
`smpl` is an `error` (`badSample`). **The player reads the samples in place**:
`formats::makeSoundFontReaderSource (next)` opens `sf2` containers and passes every other source to
`next`; the integrator passes it where `stream::makeFileReaderSource()` is used today (the
instrument host's two call sites). A PCM sample reads 16-bit frames (plus the `sm24` byte) in
8192-frame chunks from the file, a pair as two channels; nothing is extracted. Rejected: extracting
each sample to a WAV in the cache at import (a second copy of every bank; the in-place reader is
about 200 lines).

**SF3** (**source**: FluidSynth): `ifil` major version 3; `sfSampleType` flag `0x10` marks an Ogg
Vorbis sample whose `dwStart`/`dwEnd` are **byte** offsets of its Ogg stream inside `smpl` and whose
loop points are frame positions in the decoded sample (already relative; FluidSynth skips the SF2
subtraction for them). The importer reads the decoded length from the Ogg header for positions that
need it. The reader decodes a sample with JUCE's Ogg Vorbis reader over its bytes **whole on the
first read** (into the reader's memory; the store then streams from it like any file). Rejected:
decoding every sample at load (an SF3 preset's other samples are never read).

**FluidSynth measurements** (2.3.4, `fluidsynth -ni -q -g 1 -R 0 -C 0 -r 48000 -O float`, the
generated feature bank, 20 ms RMS windows, pitch from an FFT peak refined on the DTFT):

| Case | FluidSynth | Reading |
|---|---|---|
| `initialAttenuation` 100, 200, 480 cB | −4.00, −8.00, −19.20 dB | 0.4 × the specification's ÷ 10 |
| preset-level +60 cB | −2.40 dB more | the same scale, added |
| `sustainVolEnv` 200, 400 cB | −19.2, −38.4 dB | 96 dB over 0…1000 cB |
| decay 2 s to silence | −9.34 dB at 200 ms, −47.7 dB at 1 s | linear in dB, 96 dB per set time |
| release 1 s | −47.6 dB at 0.5 s | the same |
| attack 0.5 s | −20.2 dB at 50 ms, −8.03 dB at 200 ms | linear in amplitude |
| velocity 100, 64, 32 (no filter) | −4.20, −11.90, −24.0 dB | 40·log10 (v/127), `sf2Concave` |
| the same through Fc 10000 cents, Q 100 | the same −4.20, −11.90, −20.10 dB (velocity 40) | no default velocity → cutoff |
| `pan` −250 | total power unchanged | constant-power pan |
| pitch: coarse +7, fine −37, root override, correction −12, `scaleTuning` 0 with coarse −5, a 22.05 kHz sample, preset coarse +12 | 392.00, 287.46, 293.66, 218.48, 164.81, 220.00, 783.99 Hz | the specification's formulas exactly |

**Gate 10 against FluidSynth** (`AgateTests "[sf2][fluidsynth]"`, `tests/SoundFontRenderTests.cpp`;
skips without FluidSynth): every note rendered by FluidSynth from one MIDI file and by the engine
(`EngineRig`, 48 kHz, the instrument's globals as host parameters, note-on at velocity v/127, off
at 1.5 s); one absolute offset per renderer pair, set on the feature bank's centred mono note
(5.90 dB: FluidSynth's `-g 1` against Agate's unity); levels at 50, 200 and 1000 ms (20 ms RMS,
rows where both are within 60 dB of the calibration note), pitch of the strongest partial over
0.3–0.7 s where FluidSynth's own partial holds within 3 cents across the two halves. Measured
2026-12-19:

| Bank | Pitch within 2 cents | Level within 1 dB | Misses |
|---|---|---|---|
| `features.sf2` (the exact cases: levels, velocity, envelopes, pitch, filter, stereo, positions, kit) | 37 of 37 | 119 of 123 | gated, every row (since the M3 review; Settled 60): the 4 misses are held by name, the rows of *Modulation* (LFO volume at 1 s, +1.05 dB) and *Envelope mixed* (a zone whose decay needs another curve: +1.35, +5.89, +24.8 dB, `envelopeCurve`) |
| `FluidR3_GS.sf2`, 33 presets × velocity 127 and 80 | 4 of 8 | 126 of 180 | reported: `scaleTuning` sums below 0 clamped (Punch, Car-Crash), a coarse tune beyond what root and fine can carry with `scaleTuning` 25 (Bubble, `clamped`), noise and sweeps at 200 ms (Horse Gallop, Gtr. Cut Noise), the LFO volume and pitch rows of the SFX sounds |
| `FluidR3_GS.sf3` | 4 of 4 | 126 of 180 | as the SF2 (the decoded samples differ by the codec) |

The FluidR3 rows are a report tier: the bank is sound effects (noise, sweeps, LFO-modulated pitch),
where neither a single pitch nor a stable level exists for most notes. The gate's pitch and level
check runs on the feature bank. *ConvertWithMoss differs, because* it could not run here (this
session's permission policy refused it, 2026-12-19): the replacement oracles are the FluidSynth
renders and the feature bank's expectations, written by hand from the specification and the
measurements above (`tests/formats/SoundFontTests.cpp`).

**Robustness (Gate 10):** `AgateTests_formats "[sf2][fuzz]"`: truncated copies at 10,000 random
lengths, 10,000 single-bit flips, and every RIFF chunk's size set to 0, 1, its size + 1, + 46, − 2,
2³¹ and 0xFFFFFFF0, of `features.sf2`, `FluidR3_GS.sf3` and `FluidR3_GS.sf2`, each copy ending at a
page that faults when read (POSIX), listing and importing one preset. No crash, no read past the
input; the most allocated by one copy (a counting allocator, total bytes): 413 kB for the 147 kB
feature bank (2.8 ×), 1.54 MB for the 568 kB SF3 (2.7 ×), 1.53 MB for the 3.2 MB SF2 (0.48 ×),
within the gate's 4 × the input. About 6 s for the three.

**Test material:** `tests/data/formats/fluidr3/FluidR3_GS.sf2` (3.2 MB, Debian
`fluid-soundfont-gs` 3.1-5.3, MIT, its README and LICENSE beside it), `FluidR3_GS.sf3` (568 kB) and
`soundfont/features.sf2` (147 kB, 14 presets) written by `tests/data/formats/generate_soundfont.py`
(`python3 -I`; the SF3 with ffmpeg's libvorbis `-q:a 4 -fflags +bitexact`, byte-identical on a
rerun with the same ffmpeg; `--no-sf3` skips it). The SF3's first sample decodes at 17.1 dB
waveform SNR against the SF2's, at the same alignment.

### Bitwig `.multisample`

Spec: the repository's README with its XSD, and the Java reference classes (MIT, **source**). A
`.multisample` is a zip (stored recommended, "so sample-data can be streamed without prior
extraction") with `multisample.xml` at the root, or a folder with the same layout.

**Measured** on `test-data/Toy Xylophone.multisample`: 10 entries, all stored; nine 24-bit mono
44.1 kHz WAVs; every `sample-stop` equals the WAV's frame count, so **`sample-stop` is exclusive**
(no `+1`); `<velocity/>` and `<select/>` are empty (defaults); the file named `Toy Xylo C2.wav` is
mapped at root 60, an octave from what its name says in either naming convention (a test case for
the analysis NOTES' file-name parsing, which must not override a format's explicit root). The README
example writes a `round-robin="1"` attribute that the XSD does not have (**source**); readers
ignore it.

| `.multisample` | Agate |
|---|---|
| `multisample@name`, `generator`, `category`, `creator`, `description`, `keywords/keyword` | `meta.name`, `meta.generator` (source's, kept in `importedFrom`), `category`, `author`, `description`, `keywords` |
| `group@name`, `@color` | group `name`; the colour kept in `extensions.multisample.color` and mapped to the nearest tint |
| `sample@group` (index, −1 or absent = ungrouped) | that group; ungrouped samples go to a group named "Ungrouped" |
| `sample@file` | sample table (zip entry or folder file) |
| `@sample-start`, `@sample-stop` (doubles) | `start`, `end`, rounded to frames (`approximated` when fractional) |
| `@gain` (dB), `@reverse` | `level`, `reverse` |
| `@zone-logic` `always-play` / `round-robin` | none / zone `roundRobin` among the round-robin zones of the group with the same key and velocity ranges, positions in file order, `cycle` |
| `@parameter-1` … `-3` | kept in the zone's `extensions.multisample` (no Agate source; restored on export) |
| `key@root` (default 60), `@tune` (semitones), `@track` (0–2) | `key.root`, `fineTune` = 100·tune, `pitchTrack` |
| `key@low/high` (defaults 0/127), `@low-fade/@high-fade` | `key.lo/hi`; `xfade.key.in = [low, low + lowFade]`, `out = [high − highFade, high]` (fade widths in keys inside the range: **inference** from the README, checked against ConvertWithMoss's reading in M3) |
| `velocity@low/high` (defaults 1/127), fades | `velocity`, `xfade.velocity` likewise |
| `select@low/high`, fades | kept in `extensions.multisample.select`; `unsupported` unless the full range (no Agate source for Bitwig's select dimension) |
| `loop@mode` `off` / `loop` / `ping-pong`, `@start`, `@stop`, `@fade` | `loop.mode` off / forward / alternate, `start`, `end` (exclusive like the sample range), `crossfade` = fade·(stop − start) |

**As built (M3)** (`Multisample.h`: `multisample::importFile` for a zip or a folder,
`importArchive` for a stream):

- Numbers are parsed strictly; a DTD or an entity refuses the file, as does nesting deeper than 64
  or `multisample.xml` above 16 MiB.
- `tune` beyond ±1 semitone at `track` 1 moves the root by the rounded semitones (`transposed`,
  info) and keeps the rest in `fineTune`; at other tracks it is clamped to ±100 cents
  (`approximated`) (provisional; rejected: clamping always, which loses a transposition a
  key-tracked zone carries exactly).
- `velocity@low` 0 reads as 1 (Agate's range starts at 1), silently.
- `loop@fade` gives `crossfade = round(fade · (stop − start))`, clamped to the run-up from the
  zone's start (Agate's crossfade reads before the loop start; `clamped`); a loop without `stop`
  takes the entry's frame count from its WAV header.
- Group colours map to the nearest of the lane's six categorical colours in OKLab (`d92e24` → the
  rose); the hex values are copied from `common/DESIGN.md`, *Lane palette*, until M4's Theme
  (provisional).
- `@parameter-1…3`, `select` and the group colour are kept under the key `extensions`
  (`{"multisample": {…}}`) in the zone's and group's unknown-key bags; the `.agate` reader knows an
  `extensions` object on a group or zone and keeps it verbatim without a note (M3 integration).
- Report codes: `rounded` (fractional positions), `transposed`, `ignored` (`sample@round-robin`),
  `kept` (parameters), `unsupported select`, `unknownAttribute element@name`, `unknownElement
  path`, `missingFile`, `unsafePath` (a sample path that leaves the archive: that sample is left
  out), `compressedEntry` (deflated entries, extracted to the cache to play), `caseMismatch`,
  `clamped`, `noLength`.
- A sample's fingerprint is the archive's (*Fingerprint*); `importedFrom` records the archive. IDs
  are drawn from a seed of the XML's XXH64, so a file imports to the same IDs every time.

### Decent Sampler `.dspreset`, `.dslibrary`

Spec: the developer guide (**source**; *The groups element* and *The DSLibraryInfo.xml file* read
again 2026-12-19, guide version 1.40.1). A `.dspreset` is XML with a `<DecentSampler>` root; a
`.dslibrary` is the zipped library folder (a user's statement on the vendor's Q&A, **source**; no
official description found). Code: `DecentSampler.h`. The XML is refused above 16 MiB, nested
deeper than 64 levels, or with a DTD; JUCE's parser reads it.

**Entry points:** `decentsampler::importPreset (file)` (samples resolve from the preset's folder;
`ref.path` relative to it, as SFZ), `importPresetText (xml, file)`, `readLibrary (file)` (the
browser's listing: the library's name from `DSLibraryInfo.xml`'s `<DecentSamplerLibraryInfo name>`
at the shallowest level, else the file's name, and every `.dspreset` entry sorted by name;
`<presetMenu>` is not read), `importLibraryPreset (file, entry)`. A library's samples are zip
containers (`{type: zip, entry}`, `path` the library's file name) read through the zip layer:
stored entries in place, compressed ones extracted once to the cache (`zip::openArchiveEntry`).
Sample paths resolve from the preset entry's folder with `.` and `..` (presets in `Presets/` reach
`../Samples/`); a path that climbs out of the archive's root or is absolute is refused for that
sample (`unsafePath`, `error`); entry names with `..` or an absolute path refuse the whole archive
(the zip layer).

Attributes inherit `<groups>` → `<group>` → `<sample>` (the most specific level that has one wins;
of two aliases on one level the guide's `ampEnv…` spelling wins); `volume` is the exception: the
three levels multiply (`<groups>` and `<group>` volumes go to the group's level, the sample's to the
zone's), and `globalPan` and `groupPan` add to the inherited `pan`. `volume` accepts a linear value
or a `dB` suffix (a linear 0 or below is −96 dB); booleans accept `true`/`false` and `1`/`0` (the
vendor's own boilerplate writes `loopEnabled="1"`, **source**). `minVersion` is ignored silently.

| Decent Sampler | Agate |
|---|---|
| `<groups>` `volume`/`globalVolume`, `globalPan`, `globalTuning`, `glideTime`, `glideMode` | added to every group's `level` and `pan`; `globals.tune` (semitones; `approximated` where a zone has `pitchKeyTrack` < 1 without `tuningIgnoresKeyTrack`, since Decent Sampler scales it); `globals.glide` (ms); `globals.polyMode = legato` when `glideMode` is `legato` and glide is non-zero (`always`: `approximated`) |
| `<group>` `name` (else "Group n"), `enabled="false"`, `volume`/`groupVolume`, `groupPan`, `groupTuning` | group `name`, `mute`, `level`, `pan`; `groupTuning` added to the zones' tuning |
| `ampVelTrack` (0–1; 1 when absent, **inference**) | the instrument's velocity curve: `linear` at 1, else breakpoints (1, 1 − t + t/127), (127, 1) (the guide defines t = 1 as gain v/127; the blend for t < 1 is **inference**); zones that differ keep the most common (`ampVelTrack`, `approximated`) |
| `pitchKeyTrack` (0–1, clamped to 0–2) | `pitchTrack` |
| `path`, `name`, `rootNote` (required; 60 and `missingAttribute` when absent), `loNote`, `hiNote`, `loVel`, `hiVel` | sample table, zone name, `key`, `velocity` (0 → 1) |
| `loCCN`/`hiCCN` (−1 off) | `rules.cc` (up to four; partitioning) |
| `start`, `end` (inclusive; default length − 1) | `start`, `end + 1` |
| `tuning` (semitones), `tuningIgnoresKeyTrack` | cents = 100·(tuning + groupTuning), scaled by `pitchKeyTrack` unless ignored; whole semitones move the root at a key track of 1, else clamp to ±100 (`clamped`) |
| `volume`, `pan`, `output1Volume` | zone `level`, `pan` ÷ 100, `output1Volume` added to the level |
| `trigger` `attack` / `release` / `first` / `legato` / `continuous` | `rules.trigger`; `continuous` (background sounds without a note) `unsupported`: its group is muted |
| `releaseTriggerDecay` (`dB` suffix: dB/s; plain: a linear factor per second, 0 none) | `rules.releaseDecay` in dB/s (−20·log10 of the factor), 0…96 |
| `loopEnabled`, `loopStart`, `loopEnd` (inclusive), `loopCrossfade` (frames), `loopCrossfadeMode` `linear`/`equal_power` (default), `loopDuringRelease` | `loop` forward (`end + 1`), `crossfadeShape` (`linear` → `equalGain`, `equal_power` → `equalPower`), `playToEndOnRelease = !loopDuringRelease`; without `loopEnabled`, given points mean a loop (**inference**: the guide gives no default); enabled without points: the WAV's first `smpl` loop (the guide's rule), else the whole sample (`wholeLoop`, `info`; a library's samples are not opened at import, so they loop whole) |
| `attack`/`ampEnvAttack`, `decay`, `sustain`, `release`, `ampEnvHold`, `ampEnvDelay` (defaults 0, 0, 1, 0.1 s when absent everywhere: **not verified**) | `globals.ampAttack` … `ampRelease` and `env1` delay, hold from the most common values; every zone's difference as its offsets |
| `attackCurve`, `decayCurve`, `releaseCurve` (−100 logarithmic … 100 exponential; defaults −100, 100, 100) | `env1` curves: attack −value/100, decay and release value/100 (a logarithmic attack and an exponential decay both move fast first, Agate's c > 0: **inference**, the guide gives no formula); the instrument's, most common (`envelopeCurve` when zones differ) |
| `ampEnvEnabled="false"` | `oneShot` |
| `seqMode` `always` / `round_robin` / `random` / `true_random`, `seqLength`, `seqPosition` | positions that differ inside a group: zone `rrPosition`/`rrLength` (`round_robin`), random ranges (`random`, `approximated`: may repeat); positions on whole groups: group chains named after the mode (`round_robin` → cycle, `random` → random without repeat, the guide's "not the same one twice in a row"), length `seqLength` or the highest position; `true_random`: random ranges [(p − 1)/L, p/L) on the zones, exact; lengths above 16 wrap (`clamped`). The counter is per key in Agate; Decent Sampler's is **not verified** |
| `tags`, `silencedByTags`, `silencingMode` (`fast`, `normal`), `silencingDecay` | group `choke`: each tag named in some `silencedByTags` is a class (1…32, in order of use); a group's `chokeClass` is the first such tag it carries (a second: `tags`, `approximated`), `chokedBy` the classes of its `silencedByTags`; `fast` → 6 ms, `normal` → release, `silencingDecay` > 0 → that fade (2 ms…0.5 s); partitioning |
| `output1Target` `MAIN_OUTPUT` / `AUX_STEREO_OUTPUT_n` (the guide's names) | zone `output` −1 (the group's, Main) / n for n = 1…8 (Out n + 1); above 8 `approximated` to Main; `BUS_n`, `NO_OUTPUT` `unsupported` (Main); `output2…8Target` other than `NO_OUTPUT` `unsupported` |
| `sampleMode="slice_stretch"`, `beats`, `originalTempo`, `slices` | `flex` on, Follow tempo, `beats` → tempo source loop length, `originalTempo` → manual tempo; `approximated` (`sliceStretch`: the whole region through Flex, the slice points unused); `sliceGrid`, `sliceLoopMode`, `sliceEnvelope` `unsupported` |
| `playbackMode` other than `auto` | `info` (*Load into RAM* is the user's setting, not the instrument's) |
| `previousNotes`, `legatoInterval`, `delay`, `delayUnit`, `retrigger*`, `onLoCCN`/`onHiCCN`, `glideTime`/`glideMode` on a group or sample | `unsupported`, one line each |
| `<oscillator>`, `<effects>`, `<modulators>`, `<buses>`, `<ui>`, `<midi>`, `<tags>` (tag volumes), `<noteSequences>`, `<arpeggiator>` | `unsupported` (`unsupportedElement`, one report line per element kind; custom UIs are not Agate's, `PLAN.md`) |
| any other attribute or element | `unknownAttribute` / `unknownElement`, `unsupported` |

**Partitioning:** one Agate group per Decent Sampler group and combination of the settings that are
a group's in Agate (trigger, release decay, CC rules, round-robin chain, choke, the `continuous`
mute): `<name> · 2` … (`partitioned`). Envelope values differ per zone through offsets, so they
never partition.

**Oracle:** *ConvertWithMoss differs, because* it could not run here (this session's permission
policy refused it, 2026-12-19); the vendor's `SFZ2DS` was not run either. The replacement is the
generated feature preset with expectations written by hand from the guide
(`tests/formats/DecentSamplerTests.cpp`), and the vendor's 17 example presets imported with their
reports (their samples are not committed, so every sample reports `missingFile`).

**Robustness (Gate 10):** `AgateTests_formats "[dspreset][fuzz]"`: the feature preset truncated at
every byte (4,027 copies) and 10,000 single-bit flips; the feature library truncated at every third
byte, 10,000 flips, and every 32-bit field after each `PK` signature set to 0xFFFFFFF0; the two
hostile libraries (an entry named `../evil.dspreset`, one named `/etc/evil.dspreset`) are refused by
listing and import. No crash. Allocation (a counting allocator, total bytes of one import): the
intact preset 329 kB (82 × its 4 kB; 291 kB of it without its three samples' fingerprints, an empty
preset 8.6 kB: about 9 kB per zone of XML elements, zone structs and validation), the intact
library 90 kB; no damaged copy allocates more than the intact file (the worst 331 kB and 171 kB).
**Provisional reading of the 4 × bound for XML:** the bound holds against the intact file's own
allocation (a damaged copy, including a size lie, never allocates more than 4 × what the intact one
does), not against the input's byte count, which a text format that expands each 130-byte
`<sample>` into a zone cannot meet; *Proposed changes* lists it for `PLAN.md`.

**Test material:** `tests/data/formats/decentsampler/examples/` (the 17 example presets' texts as
published, MIT, LICENSE and README beside them, 53 kB); `features/Features.dspreset` with three
0.25 s 22.05 kHz tones (`looped.wav` carries a `smpl` loop), `features.dslibrary` (a deflated zip
with `DSLibraryInfo.xml`, a preset in `Presets/` reaching `../Samples/`, a deflated and a stored
tone), `hostile-dotdot.dslibrary`, `hostile-absolute.dslibrary`: 51 kB in all, written by
`tests/data/formats/generate_decentsampler.py` (`python3 -I`; fixed zip dates, byte-identical on a
rerun).

### WAV, AIFF metadata

The importers read the root key and loops that a format leaves to the file (SFZ without
`loop_mode`, `pitch_keycenter=sample`) through JUCE's readers: `smpl` gives `MidiUnityNote`,
`MidiPitchFraction`, `NumSampleLoops` and `Loop0Start`/`Loop0End`/`Loop0Type`; `inst` gives
`MidiUnityNote`, `LowNote`, `HighNote`, `Gain`; `acid` gives `acid tempo`, `acid beats`, `acid root
note` and its flags (**source**: key names in `juce_WavAudioFormat.cpp`). Both the `smpl` and the
`inst` parsers write the key `MidiUnityNote` into one metadata map (**source**: lines 390 and 474),
so when both chunks exist the later one wins: Agate reads these two chunks itself (a few lines of
RIFF walking) to tell them apart. The `smpl` loop end is treated as inclusive (`+1`): **not
verified** against the chunk's specification text (not read in this run), to be confirmed in M3
against files whose loops are known.

## Export

Exporters write from the document; each returns a report of what the target format cannot hold,
shown before the files are written (**Agate's design**).

### SFZ

One `.sfz` beside the samples: either referencing the samples where they are (relative paths from
the `.sfz`) or with *Collect samples* copying them into `<Name> Samples/`. Written: a header comment
with the generator, `<control>` with `default_path` when collecting, `<global>` with the
instrument's voice, one `<group>` per Agate group with its rules and offsets folded into values,
one `<region>` per zone; v1 opcodes where they suffice, then v2, then ARIA (sfizz reads all three).

| Agate | SFZ | Lost or changed |
|---|---|---|
| zone mapping, root, fine tune, pitch track, level, pan, start, end, reverse, one-shot, loop | `lokey`, `hikey`, `lovel`, `hivel`, `pitch_keycenter`, `tune`, `pitch_keytrack`, `volume`, `pan`, `offset`, `end` (−1), `direction`, `loop_mode`, `loop_start`, `loop_end` (−1), `loop_crossfade` | loop crossfade shape; fractional loop points (rounded); `alternate` → `loop_type=alternate` (v2); fades in/out, `anchor`, `keyLevel` |
| xfades | `xfin_*`, `xfout_*`, `xf_*curve` | `linearDb` curve → `power` |
| rules | `sw_*`, `loccN`/`hiccN`, `lochan`/`hichan`, `lobend`/`hibend`, `lobpm`/`hibpm`, `trigger`, `rt_decay`, `seq_*`, `lorand`/`hirand` | articulation by note expression; random round robin's no-repeat (becomes `lorand`/`hirand`); chains across groups become per-group `seq_*` |
| choke, voice limits, outputs | `group`, `off_by`, `off_mode`/`off_time`, `polyphony`, `note_polyphony`, `output` | |
| envelopes, filters, LFOs | `ampeg_*`, `fileg_*`, `pitcheg_*`, `fil_type`, `cutoff`, `resonance`, `fil2_*`, v1 LFOs; ARIA `ampeg_*_shape` for curves | drive, parallel routing and blend, ladder (→ `lpf_4p`), env3 and LFO 4 unless they map to a v1 destination |
| matrix | `*_onccN`, `*_curveccN` with `<curve>` headers, `fil_veltrack`, `amp_velcurve_N`, `pitchlfo_depthccN`… | slots whose source or target has no SFZ form (note expressions, MPE, random → anything but offset/pitch/cutoff, Via) are listed |
| macros | each macro becomes a CC (CC 20 + index), `label_ccN` its name, `set_ccN` its value | host automation of the macro becomes MIDI CC |
| Flex | a rendered Flex file (`rendered`) is exported in place of the original; otherwise lost | |
| Quick, UI state, analysis cache | not written | |

**As built (M3)** (`SfzExport.{h,cpp}`: `exportSfz (instrument, sfzFile, options)` returns the text,
the report and the sample copies; `writeSfz` writes through a temporary file and copies the samples
when collecting). **Agate's design**, with the alternative not taken:

- **Layout.** A header comment, `<control>` (`default_path` when collecting; each macro a slot reads
  as `label_ccN`/`set_ccN`; the extension's `set_ccN`), `<curve>` headers from index 7 for slot
  breakpoints, `<global>` (amplitude envelope from the host parameters, `fileg_*`/`pitcheg_*` only
  when a slot reads ENV 2 or 3, filters, velocity curve, bend, key-switch range, v1 LFO rates,
  unscoped slots), one `<group>` per Agate group (label, rules, trigger, choke, voices, crossfade
  curve, its scoped slots), one `<region>` per zone with every value spelled out (`loop_mode`
  always, `amp_keycenter` = root beside `amp_keytrack`, group level and pan folded into `volume` and
  `pan`, offsets folded into the region's envelope, cutoff and resonance values). Rejected: v2
  `<master>`/`egN` forms (sfizz reads v1 fully; v1 keeps other players working).
- **Macro CCs.** A macro named "CC N" goes back to CC N when free; the others take free CCs from 20
  up, skipping 1, 7, 10, 11, 64, 66, 67 and every CC a slot, rule, crossfade or `set_ccN` uses.
  Rejected: CC 20 + index (it collided with plain CC slots in the feature file's round trip).
- **Choke.** `group` = the class, `off_by` = the lowest class that chokes the group (`lost` when
  more than one), `off_mode` `normal` for release, `fast` for 6 ms, else `time` + `off_time`.
- **Round robin.** A zone's own `seq_*` as is; a group chain in cycle mode becomes each zone's
  `seq_*` (`approximated`), a random chain is `lost`.
- **Numbers** have six significant digits (a float sum reads 0.3, not 0.30000001); frames are
  integers; `loop_crossfade` is written exact in seconds at the sample's rate, or at 48 kHz
  (`approximated`) when the rate is unknown.
- **The report** (codes `lost` and `approximated`, by `what`, counted): drive and drive offsets,
  parallel routing, blend, ladder (→ `lpf_4p`), ENV velocity sensitivities, LFO 4, LFO shapes other
  than a free triangle, envelope curves (→ ARIA shapes), the instrument's voice cap, glide mode, MPE,
  the articulation CC, volume CCs, the host parameters SFZ does not hold, every matrix slot without
  an SFZ form, bypassed slots, articulation rules, release velocity, random chains, several choking
  classes, zone fades, the loop crossfade shape, mute and solo, Flex (the rendered file when there
  is one); `info` for tints, the anchor, Quick and the latched key switch.
- **Samples inside a container** (the M3 review; Settled 58): SFZ has no way to name a member of an
  SF2 or a zip, so a zone playing one (an SF2 or Decent Sampler import, a `.multisample` or a pack)
  writes `<Name> Samples/<stem>.wav`, collecting or not, decoded on `writeSfz` (an SF2 sample
  through the SoundFont reader, a zip's WAV entry copied byte for byte, another zip entry decoded
  and written as WAV at its own depth), each with an `info` item `containerSample`. Before, the
  `.sfz` named the `.sf2` or the archive and every player read it as one unreadable sample.
  Rejected: refusing the export (an SF2 to SFZ is a common conversion). Tested:
  `[sfz][export]` writes features.sf2 and Toy Xylophone, the WAVs equal the source frames bit for
  bit, and the `.sfz` reimports with no sample missing.
- **Labels** (`group_label`, `label_ccN`) hold the rest of their line, so a name holding `=`, `<`,
  `>` or `//` would end the label or open an opcode or a header: those become `-`, `(`, `)` and
  `/`, reported `approximated` `label` (Settled 58).
- **A changed sample is never exported** (Settled 59, every exporter): `exportLocationOf` gives the
  sample's location as the host resolved it and re-reads the fingerprint of a found file; a file
  whose fingerprint differs from the document's is left out and reported `changedSample` (pack and
  `.multisample`) instead of shipping another recording under the instrument's name. A sample with
  no location is looked for at its absolute path the same way.

### Bitwig `.multisample`

A stored zip (Agate's writer) with `multisample.xml` and the samples under their names; the
README says embedded samples "should be RIFF WAVE files", so FLAC, AIFF and Ogg samples are
converted to WAV at their own bit depth (Ogg to 32-bit float) on export, and the report says so.
Written: name, `generator` "Agate", category, creator, description, keywords; groups with name and
colour; per zone `file`, `sample-start`, `sample-stop` (exclusive), `gain` (zone + group level),
`reverse`, `zone-logic`, `key` (root, `tune` = fineTune/100, `track`, ranges, fades), `velocity`,
`select` (restored from `extensions` or the full range), `loop` (mode, start, stop, `fade` =
crossfade/(stop − start)), `parameter-1…3` from `extensions`. **Lost:** everything the format
leaves to "the preset of the relevant instrument" (its README): envelopes, filters, LFOs, matrix,
macros, group rules (key switches, CC ranges, channels, release triggers), choke, voice limits,
outputs, pan, fades, anchor, Flex (a rendered file is exported instead), Quick, crossfade
curves, `playToEndOnRelease`, round-robin chains across groups.


**As built (M3)** (`multisample::exportFile`, `exportLosses`): `exportLosses` lists what will be lost
before writing (code `lost`, by field, with counts; reverse loops and round robin `approximated`).
WAV samples are copied byte for byte; the others are converted with JUCE's writer at their own bit
depth (float sources to 32-bit float) and reported `converted`; an SF2 sample needs the decoder
hook (`SampleDecoder`), else it is `unreadableSample`. A sample not found leaves its zones out
(`missingSample`). Entry names are made unique ignoring case (" (2)"). The group colour written is
the imported one while the tint still maps to it, else the tint's colour; a group at tint 0 without
an imported colour gets none, so a round trip adds no colour. A reverse loop is written forward.
`select` is written only from `extensions`.

## Round trips and the oracle (Gate 10)

- **Projections:** for each format, the *carried field set* is the set of zone and group fields
  the format represents (the tables above). A round trip `import F → export F → import F` must
  give equal documents on the carried set: integers exact (keys, velocities, positions, round
  robin), fine tune within 0.01 cent, levels within 0.001 dB, times within 1 µs or 10⁻⁶
  relative, loop positions exact after rounding to the format's precision. `Agate → export F →
  import F` must equal the original's projection on the carried set. `.agate` save → load → save
  is byte-identical, and `.agatepack` → unpack → repack keeps every sample's fingerprint.
- **ConvertWithMoss as oracle:** each committed source library is converted by ConvertWithMoss to
  `.multisample` (the format both read most completely), once, offline, by a script in
  `plugins/agate/tools/`; its outputs (XML only, a few kB each) are committed as expectations, with
  the ConvertWithMoss version. The test compares Agate's mapping table of the source with Agate's
  import of that expectation: key ranges, velocity ranges, roots exact; start, end, loop within
  ±1 frame (inclusive/exclusive conversions); tune within 1 cent; gain within 0.1 dB. Each
  disagreement is triaged once and recorded in this file as "ConvertWithMoss differs, because …"
  or fixed. CI needs no Java.
- **FluidSynth as a second oracle for SF2** (installed here, 2.3.4): `fluidsynth -F out.wav -r
  48000 file.sf2 test.mid` renders the committed SF2 set; Agate's render of the same MIDI is
  compared per note on pitch (within 2 cents) and level envelope (within 1 dB at 50, 200, 1000 ms):
  a *report* tier first, a gate once the attenuation question (*SF2*, `initialAttenuation`) is
  settled.
- **Fuzzing:** the four parsers, the zip reader and the `.agate` reader read untrusted files; the
  `.agate` reader's copies run since M1 (*Implementation (M1)*). M3
  adds a fuzz target per parser (libFuzzer where the toolchain has it), seeded with the committed
  set, and a CI run of the seeds; no crash, no read outside a chunk, no allocation above the file
  size × 4.

- **`.multisample` as built (M3):** ConvertWithMoss was not run (this session's permission policy
  refused to execute it again; *Test material*), so the oracle for `.multisample` is the
  replacement named there: Toy Xylophone's mapping read by hand from its `multisample.xml`, its
  lengths from the WAV headers through the in-place reader, and hand-written expectations for the
  feature file. Both committed files go import → export → import equal on the carried set (less the
  feature file's zone on a missing sample, left out and reported), WAV entries byte-identical;
  Agate → export → import over 60 generated instruments (a WAV kept; a 24-bit AIFF, a FLAC and a
  32-bit float WAV converted; up to 3 groups of 5 zones with loops, round robin, fades, fine tune,
  pitch tracking, reverse) equal on the carried set, converted samples decoding bit-identical. No
  disagreement to triage. Toy Xylophone's C3 played through the processor from inside its archive
  equals the decoded entry bit for bit.
- **SFZ as built (M3):** ConvertWithMoss was not run (this session's permission policy refused
  it again), so "ConvertWithMoss differs" has nothing to record; the oracle is the replacement
  under *Test material*: the feature file's expectations written by hand from the mapping table
  (`[sfz][import]`: the feature file's mapped values checked one by one, 256 checks), ganjo's paths and round
  robins read by hand, and sfizz's parser as the syntax reference. The round trips compare a
  projection of what each zone plays, not the data's layout, since a re-import may group and fold
  differently (`tests/formats/SfzRoundTripTests.cpp`): per zone the sample's file name, key and
  velocity ranges and fades, crossfade source and curve, positions, loop, output, round robin,
  random range, every rule, the choke relation (classes renumbered by first use, only classes some
  group is choked by), voices, and its slots (macros by name, constant pitch slots folded in), all
  exact; pitch and level at both ends of the range, pan, effective envelope times and sustains,
  cutoff (octaves) and resonance within 2 × 10⁻³ relative; per instrument the velocity curve at nine
  velocities, bend, key-switch range, filter types, the values of the macros slots read and the
  extension's `set_ccN`. Since the M3 review the instrument level also compares each LFO a slot
  reads (shape, rate, delay, fade), each active filter's key tracking and centre, and the
  envelope curves of ENV 1 and of every envelope a slot reads; the import gives an LFO a slot reads
  but no region sets a rate for the spec's 0 Hz triangle (Agate's floor, 0.01 Hz), which it had left
  at the engine's default sine.
- **Decent Sampler and `.multisample` start offsets** (the M3 review): a zone's `anchor` and loop
  start were left at 0 when the file set a start and no loop, and the validation then reported a
  `clamped` item the file never caused; both importers set them to the start (tested in `[dspreset]`
  and `[multisample]`).
- **FluidSynth gated** (Settled 60): every row of the feature bank is a gate row (pitch within 2
  cents, level within 1 dB at 50, 200, 1000 ms) through the shared kit's `checkRows`; the four rows
  that differ are held by name: preset 9 key 60 at 1000 ms (1.05 dB) and preset 13 key 62 at 50,
  200 and 1000 ms (1.35, 5.89, 24.8 dB): the LFO's volume modulation at 1 s, and a zone whose decay
  needs another curve than Agate's (`envelopeCurve`, *Gate 10 against FluidSynth* below;
  **measured** 2026-12-19). Before, presets 9 and 13 were left out of the check, so a regression in
  their other rows went unseen. FluidR3 stays reported (`[sf2][fluidsynth]`).

## Test material

Committed under `plugins/agate/tests/data/formats/`, each set with its licence file beside it,
5.72 MB in all (**measured** at the M3 integration, 5,724,035 bytes) (**Agate's design**; licences checked in this run, **source** for each):

| Set | Licence (checked) | Size | What it covers |
|---|---|---|---|
| Bitwig *Toy Xylophone* (`test-data/` of the Bitwig repository) | MIT, Copyright (c) 2021 Bitwig (the repository's LICENSE; no separate notice for the test data, so the repository licence covers it: **inference**) | 675 kB | a real `.multisample` from its authors: stored zip, 24-bit mono, defaults, a name/root mismatch |
| SFZ texts from sfzinstruments: `ganjo` (backslash paths, spaces, `seq_*`), `karoryfer.cowsynth` (17 patches), a subset of `virtuosity_drums` and `karoryfer.frankensnare` (`#include`, `#define`, `<master>`, `<curve>`, CC modulation, `group`/`off_by`), `sfztemplates` | CC0 1.0 (each repository's LICENSE, line 3 "CC0 1.0 Universal") | < 1 MB of text | real-world syntax at scale; **the audio is not committed**: mapping tests run with samples missing (zones load silent and marked) and compare mapping tables |
| `FluidR3_GS.sf2` (Frank Wen) | MIT ("I hereby release Fluid under the MIT license", Debian `fluid-soundfont-gm` copyright; COPYING not opened, **not verified** beyond that file) | 3.2 MB | **measured**: `ifil` 2.1, 33 presets, 48 samples (40 mono, 4 left/right pairs), 38 distinct instrument-level and 12 preset-level generators, 58 instrument modulators |
| an SF3 made from `FluidR3_GS.sf2` by a committed script (samples to Ogg Vorbis with ffmpeg's libvorbis, available here) | MIT (derived) | 568 kB (**measured**, 567,670 bytes) | SF3 byte offsets, relative loops |
| Decent Sampler examples 001 (boilerplate) and the presets of 007, 012, 013, 015 as text | MIT, Copyright (c) 2024 Decent Samples (the repository's LICENSE) | text only | the vendor's own idioms (`dB` suffix, `loopEnabled="1"`, inheritance from `<groups>`) |
| generated feature files, one per format (`.sfz`, `.sf2`, `.multisample`, `.dspreset` and a `.dslibrary` zip), written by a committed script with short synthetic tones (0.25 s, 16-bit) | CC0 (ours) | ≈ 1 MB | every mapped opcode, generator, attribute; every `unsupported` item once (the report must list it) |

The full libraries stay out of the repository; `.cache/agate/` (gitignored) holds anything larger
that a local run wants.

**ConvertWithMoss here (2026-12-02):** version 21.0.0 (released 2026-11-22), LGPL-3.0 (GitHub's
licence detection). GitHub releases carry no binaries; the vendor's download page links a Linux
`.deb` (53,148,146 bytes, SHA-256 `b600c44d…1a530d`), which was downloaded and unpacked (not
installed) to `.cache/agate/tools/convertwithmoss-21.0.0/` (151 MB: the application and a bundled
Java runtime made by `jpackage`). **It was not run**: this session's permission policy refused to
execute a downloaded binary, so whether it runs on this machine is **not verified**. Building from
source needs JDK 25 and Maven (`pom.xml` targets 25; the README says 25 is the minimum); this
machine has an OpenJDK 21 runtime and no `javac`. CLI usage per its README: `ConvertWithMoss -s
<source> -d <destination> [-p key=value,…] SOURCE… DESTINATION_FOLDER`, `-a`/`-ad` to analyse
only; the format names are listed by giving an unknown one. The user runs
`.cache/agate/tools/convertwithmoss-21.0.0/opt/convertwithmoss/bin/ConvertWithMoss -h` once to
confirm. **If it cannot run**, the replacements are: FluidSynth renders for SF2 (above); Bitwig's
own Java reader (MIT, in the repository) for `.multisample` parsing; sfizz's parser (BSD-2) as the
reference for SFZ syntax; the vendor's `SFZ2DS` converter (MIT, `DecentSamples/SFZ2DS`, **not
run**) for SFZ-to-Decent-Sampler expectations; and hand-written expectations for the generated
feature files, which cover every mapped field anyway.

## Content (`PLAN.md`, *Content*)

Checked 2026-12-02 from the sources named; sizes from the repositories' file trees (sum of blob
sizes via the GitHub API) or the archive's file list (**measured**).

| Library | Licence (official source) | Attribution | Separate pack allowed | Size |
|---|---|---|---|---|
| **VS Chamber Orchestra 2: Community Edition** (Versilian Studios; recorded by Sam Gossner and Simon Dalzell) | **CC0 1.0** (the repository `sgossner/VSCO-2-CE`, LICENSE: the full CC0 1.0 text; Versilian's page: "under a Creative Commons 0 (i.e. public domain) license", "no rules, no royalties"). The 2016 `Readme.txt` *asks* not to sell the samples directly and to credit Versilian Studios/Sam Gossner and Ivy Audio/Simon Dalzell with a link to the homepage: requests, not licence terms | not required; we give it: "Contains samples from VS Chamber Orchestra: Community Edition by Versilian Studios (Sam Gossner) and Ivy Audio (Simon Dalzell), CC0 1.0, https://versilian-studios.com/vsco-community/" | yes (CC0); a free pack honours the "do not sell" request | 3.24 GB, 3,168 WAV (repository); "3 GB", "3,000 samples", 44.1 kHz 16/24-bit (Versilian's page); SFZ release 1.1.0 (2019-01-17). The page names it "2.1.1 Community Edition" |
| **Versilian Community Sample Library (VCSL)** (Versilian Studios) | **CC0 1.0** (`sgossner/VCSL`, LICENSE; README: "no royalties, no credit, no special terms"); a superset of VSCO 2 CE by its README | not required | yes | 6.16 GB, 4,231 WAV + 18 Ogg; last pushed 2026-01-14 |
| **Salamander Grand Piano V3** (Alexander Holm; Yamaha C5, 16 velocity layers) | **CC BY 3.0 Unported** (archive.org item `SalamanderGrandPianoV3`, `licenseurl` http://creativecommons.org/licenses/by/3.0/, creator Alexander Holm; uploaded by a third party, not by the author; the sfzinstruments port ships the CC BY 3.0 legal code). No relicensing found | **required** (§4(b)): "Salamander Grand Piano V3 by Alexander Holm, CC BY 3.0 (https://creativecommons.org/licenses/by/3.0/), https://archive.org/details/SalamanderGrandPianoV3; trimmed and converted for Agate", with the licence URI in the pack (§4(a)), notices kept, no technical restriction, no implied endorsement | yes, under §4: the licence or its URI with every copy, credit, no added terms | 48 kHz/24-bit 1,448 MB, 44.1/16 489 MB (tar.bz2), Ogg 78 MB; the sfzinstruments FLAC port 0.75 GB |
| **Osiris Piano** (Versilian Studios and Karoryfer Samples, sfzinstruments) | **CC0 1.0** (repository LICENSE) | not required | yes | 1,242 FLAC, 483 MB |
| Karoryfer Samples instruments (sfzinstruments, e.g. Gogodze Phu, Swagbass, Big Rusty Drums) | **CC0 1.0** (repository LICENSEs) | not required | yes | 14 MB – 1 GB each |

**Recommendation:** build the factory pack from CC0 material first (VCSL for orchestral and
percussion; Osiris or Salamander for the piano, chosen by listening in M5). VCSL does not supersede
VSCO 2 CE after all: at the commit the pack pins (`c1ea7bc`) it has no bowed strings, orchestral
winds or brass, so those come from VSCO 2 CE (M5, the content step). Salamander is the better-known open piano and its CC BY 3.0
terms are easy to meet; if chosen, the attribution goes into `meta.licence`, the pack's
`Licences/`, the manual and the release notes. Every file that enters the pack gets its licence
recorded beside it, as the plan requires.

**As built (M5, 2026-12-19):** `tools/content/README.md` holds the rules and the commands. CC0 only:
VCSL, VSCO 2 CE, Osiris Piano (mic A, two layers; the piano choice waits for the listening pass), two
Karoryfer libraries (the legato vocal tutorial, Caveman Cosmonaut) and Virtuosity Drums, each pinned to
a commit with its CC0 text checked on download; 17 instruments, one stored `.agatepack` of 243.1 MB,
FLAC at the source's rate and depth; every file with its size and hashes in
`tools/content/sources.lock.tsv`. `AgateContent` (Agate's analysis, document and pack writers and
processor) builds and checks it: no missing sample, every root against the source mapping, every loop
within the seam metrics, every chord and demo peaking below −1 dBFS (**measured**, `out/check.tsv`).
Credit goes into the pack's `Licences/ATTRIBUTION.md` although CC0 asks none. Since the fix step
(Settled 97) a zone carries its source's `tune` and `one_shot`, keys two regions share go to the nearer
root, and the check compares both and refuses two non-round-robin zones that sound together; the
rebuilt pack (243.1 MB, SHA-256 `a588b785…8bac97`) passes all 17, the voice's worst zone 12 cents off
the tracker (it was up to 50 without its tunes).

## Name screen (`PLAN.md`, *Open* 1)

Web searches on 2026-12-02 (general web search, GitHub's repository search). Registers were **not
queried**: this run has no access to the USPTO, EUIPO, DPMA or WIPO databases; the trademark lines
below come from third-party aggregator pages (Justia, Trademark Elite, Markinton), some of which
refused direct fetches, so their details are as quoted in search results.

| Name | Found | Reading |
|---|---|---|
| **Agate** | No audio plugin, sampler, DAW or music software named Agate (searches: "Agate" audio plugin VST; "Agate" sampler plugin music software; KVR "Agate" plugin; "Agate" music app/synthesizer/DAW/audio software; GitHub repositories named agate: the top results are a Python data-analysis library `wireservice/agate` (1.2 k stars), `tikv/agatedb` (key-value store), `mbrubeck/agate` (Gemini server), an API gateway; one zero-star "Electron-based music player" `Dilatorily/agate`). Name-alike audio products: *Unagated* (a gate plugin, Wire Grind), *Stagate*, *Renegate* (gates). Trademarks: **AGATE**, US serial 97339283, registration 7184508, registered 2023-10-03, class 9, owner FranklinWH (energy storage: batteries, inverters, power distribution; the two aggregators disagree on the owner entity); **AGATE**, US serial 75129968, Agate Technologies, class 9, dead (cancelled 2005); *Agate Software, Inc.* (a company name; its marks are INTELLIGRANTS, QSOLVE) | **Keep, with caution.** No conflict in music software found. The live US class 9 mark covers energy-storage goods, not audio software, but class 9 also holds downloadable software, and the EU/German registers were not checked: the user's register check (EUIPO, DPMA, WIPO Global Brand Database, class 9 and 42) stays open before release |
| **Galena** | No audio plugin, synth, sampler or music software named Galena (searches: "Galena" audio plugin/VST/synth/sampler; "Galena" software product music/audio trademark) | clear on the web search; a valid fallback |
| **Geode** | **MeeBlip Geode**, a hardware monophonic synthesizer (2019, reissued as a "Nightshade Edition"), sold to the same musicians | **switch away**: drop Geode as a fallback (same market, an existing instrument) |

## Browser back end (Gate 13)

`PLAN.md`, *Browser*, M3; the UI is M4's. This file owns Gate 13 (**Agate's design**, decided in
the M0 integration; every figure is a target for M3 to measure).

- **Listing** runs on a background thread: `juce::RangedDirectoryIterator`, names, sizes and
  extensions only, no file opened; entries go to the message thread in batches of at most 256
  through a queue the message thread drains on a 16 ms timer, so the message thread never walks a
  folder. A drain takes batches until 1 ms has gone (`Browser::serviceBudgetMs`, one batch at
  least) and lays the list out once (M5: one batch a frame took a 10,000-file folder 265 frames
  and the merges' total grew with the list).
- **Header reads** (the info line: length, rate, bit depth, channels; root key and tempo from the
  header or the name; *Import*'s 1 MiB limit for instrument formats) run on a second background
  thread, visible rows first; analysis results come from the cache keyed by the fingerprint
  (`../dsp/analysis/NOTES.md`, *The cache*).
- **The preview voice** is one voice outside the engine's pool (`../dsp/engine/NOTES.md`,
  *Outputs*: always through Main), with its own player state and one ring of its own allocated in
  `prepareToPlay`, so it never takes a voice or a ring from the instrument. A click asks the sample
  store for the file's head (`../dsp/stream/NOTES.md`, *Load*); when it is ready the message
  thread posts *preview start* through an SPSC queue the audio thread drains at the block start;
  the rest streams like any voice. A new click or a host stop ends the current preview with the
  2 ms fade.
- **Measured in M3** (`AgateTests "[browser]"` and `AgateMeasure browser`): (a) listing a generated
  folder of 10,000 files: the longest gap between the message thread's 60 Hz timer callbacks
  during the listing ≤ 20 ms (one frame plus jitter), and no allocation on the audio thread
  (`common/testing/Allocations.h`) while it runs; (b) preview latency: from the click's message-thread call to
  the first non-zero output sample, timestamped on the audio thread, for a file generated in the
  run and never read before (kernel page cache dropped for it with `posix_fadvise
  (POSIX_FADV_DONTNEED)`), ≤ 50 ms on the SSD at 48 kHz, block 512; (c) with the polyphony cap
  full, starting and stopping previews leaves the steal counter at 0 and every instrument voice's
  output bit-identical to a run without previews (Out 2 routing, so Main's preview does not mix
  in).

### As built (M3)

Five pieces, the first three in the formats area (no plugin code; `AgateTests_formats "[browser]"`):

- `BrowserFiles.{h,cpp}`: the kind of every name the browser shows, by extension only (WAV,
  AIFF, FLAC, OGG; `.agate`, `.agatepack`; SFZ, SF2, SF3, `.dspreset`, `.dslibrary`,
  `.multisample`; other names are not listed, nor are dot-names); the search query; the places.
  - **Query.** Words match the name (case-insensitive, every word); a type word (`audio`,
    `instrument`, an extension, `ds`, `multi`, `pack`, `sf`, or `type:<word>`) narrows the kinds;
    a note name (`C3`, `F#2`, `Bb-1`) or `key:<0…127>` narrows to that root key. The note follows
    the Middle C setting (C3 = 60 by default, `../dsp/analysis/NOTES.md`). A bare number is a name
    word, never a key: "808" must find the 808s. A file's key for the search is the name's
    (`analysis::parseName`) or a header root the info reads already found; the search never opens
    a file.
  - **Places** (favourites in the user's order, the factory folder, recent audio files, recent
    instruments, 20 each, newest first) are an XML text kept in the user's settings file
    (`common/plugin/SettingsFile.h`, key `browserPlaces`), never in the session. The factory folder
    defaults to `userApplicationDataDirectory/Myzel Audio/Agate/Factory`. A search walks the
    favourites, then the factory folder.
- `BrowserListing.{h,cpp}`: one thread ("Agate browser listing") walks a folder (its own entries)
  or the places (recursively, symbolic links followed without cycles, folders not matched) with
  `RangedDirectoryIterator`, never opening a file, and queues batches of at most 256 under a mutex
  the message thread takes once per drain. A new walk bumps a generation; batches of an older one
  are dropped. A search stops at 10,000 matches and says so (`truncated()`). The list is ordered
  folders first, then by natural name order; the drain merges each batch in (`Listing::listOrder`).
  The listing thread gives each entry its order key (`orderKey`: case folded, a digit run as its
  length then its digits, leading zeros after, whitespace runs as one; ordered as `compareNatural`
  orders plain names, a `[browser]` test) and sorts each batch, so the message thread's merge
  compares keys, not names (M5: the 10,000-file merge's compares were most of a drain).
- `BrowserInfo.{h,cpp}`: the info line, on a second thread ("Agate browser info"), the rows on
  screen first (`prioritise` puts them at the queue's front), each file read once per size and
  modification time. Every read goes through a bounded stream that counts the bytes and records
  the ranges, so the 1 MiB limit is checked, not assumed.
  - Audio: the format's own reader for rate, bits, channels, length; for WAV a chunk walk that
    reads only the first `smpl`, `inst` and `acid` (at most 64 KiB each) and skips `data`
    (`analysis::readHeader` loads whole WAVs up to 64 MB, too much for a list). Since the M3 review
    the walk reads through the same bounded stream with a budget of 1 MiB beyond the format
    reader's, stops at the RIFF chunk's end and the file's, and takes a chunk kind once: a WAV of
    thousands of small `smpl` chunks read them all before; AIFF through
    `analysis::readHeader`. The root key comes from the header, else the name, else the analysis
    cache (a voiced pitch, by fingerprint); the tempo from `acid`, else a name's "120 bpm". The
    info says which (`Source`).
  - Instruments, at most their first 1 MiB: SFZ regions and groups counted; `.dspreset` samples
    and groups counted; `.agate` its name and counts when the whole document fits; SF2 and SF3
    walked as RIFF (`INFO`: name, `ifil` 3 = SF3; `sdta` skipped by its size; `pdta`: the
    presets from `phdr` sorted by bank and program, zones from `shdr`); `.multisample`,
    `.dslibrary` and `.agatepack` through `juce::ZipFile` on the bounded stream (the central
    directory and one small entry: `multisample.xml`, each `.dspreset`'s name, the pack's
    `manifest.json`). A file larger than what was read is marked `partial`.
- `BrowserCache.{h,cpp}`: the analysis cache on disk, a `ResultCache` under
  `../dsp/analysis/Cache.h` (*The cache* there). One file per key, under a folder per analysis
  version (`<cache>/v<N>/<CacheKey::fileName()>`; the M3 review: an older Agate and a newer one
  sharing the cache deleted each other's entries as mismatched), holding magic `AGAC`, a format version (1), the analysis version, the key echoed, the
  file's rate, channels and frames, then tagged sections (pitch, loudness, onsets, loop, crop),
  each with its length. Every read is bounds-checked; a short, flipped or mismatched entry is
  treated as absent and deleted. Writes go through a temporary file and a rename. The cache is
  held to 256 MB by deleting the least recently used files (a hit touches the file's time) on the
  first write of a run and every 100 writes. `TieredCache` keeps a memory cache in front;
  `sharedAnalysisCache()` is one per process.
- `src/dsp/engine/Preview.{h,cpp}` (the audio side) and `src/plugin/BrowserPreview.{h,cpp}` (the
  message side), with `AgateProcessor::getPreview()`, and `src/plugin/Browser.{h,cpp}`, the
  facade M4's sidebar drives: places and settings, open and search, the rows on screen, the info
  lines, select (Auto-preview; the pitch job for a selected audio file with no root, run urgent on
  its own one-worker service with the disk cache behind it), preview, Load (every instrument format
  through `importInstrument`, a bank's preset by its `item`; an audio file onto a group with
  `addToGroup`), Send to (`InstrumentBuilder::drop` with the
  target, no key: each target's default). The browser's own settings (Auto-preview, pitch, follow
  tempo, preview level, Middle C) sit beside the places (key `browserSettings`).
  - **Several instances share the settings file** (Settled 61): every change re-reads the file
    under a process-wide named lock (`juce::InterProcessLock`), applies itself and saves, so two
    plugin instances or a host's two processes keep each other's favourites; recent files are
    queued and written one second after the last use (and when the browser closes), so a run of
    previews costs one write, not one per click. Rejected: one writer per process (a host
    sandboxes plugins in separate processes); writing on every preview (a file write on each click).
  - **Load checks the name, not the content** (the M3 review): `load` tells an instrument by its
    name (a folder holding `multisample.xml` counts as `.multisample`), as a drop does, and the
    worker's import refuses a misnamed file with a report; sniffing the bytes opened the file on
    the message thread, which a slow or network folder stalls.
  - **The preview voice.** A click asks the shared store for the file as a one-zone instrument
    planned to stream (its head only, `planResidency` with `loadIntoRam` off; the store shares a
    version with an instrument that uses the same file). With the header known the request goes
    out at once; otherwise a worker thread reads the header first. When the head is ready the
    message thread posts a start (the data, its ring, the region, ratio, gain, and a Flex slot when
    it follows the tempo) through a 16-entry SPSC queue; the audio thread takes the newest start at
    the block start. It renders with its own `VoiceSource` and player into its own scratch and adds
    to Main after the engine, at the preview level (default −12 dB, not scaled by Volume). A new
    click, a stop, the host's transport going from playing to stopped, or an underrun ends the
    current preview with a 2 ms raised-cosine fade; the next starts when the fade ends. A looping
    instrument zone plays 4 s, then releases with a 100 ms fade; a stop, a new click or a host stop
    during that release shortens it to 2 ms from the gain it has reached (the M3 review: Gate 13 (b)
    could wait up to 100 ms behind a release). Offline renders play no preview.
    The message side holds each preview's data until the audio side no longer uses it (the voice
    publishes the oldest serial in use), then frees it after `syncWithLoader()`.
  - **Rings**: the preview's own pool of 1 + 4 spare rings sized for 96 kHz, made when the preview
    is first used and prepared with the processor from then on; a faster file gets a pool of its
    own. **Pitch**: the file's own, or the key last played against its root (60 when unknown).
    **Instruments**: `.agate` read on the worker, the zone middle C plays at velocity 100, else the
    nearest; the other formats say "not previewed yet" until the integrator sets the shared
    importer (`BrowserPreview::setInstrumentReader`).

**Measured** (2026-12-19, `AgateMeasure browser --quick`, load average 10.1: the host was busy
with other builds, so the timed figures are void under the load rule and are to be re-measured on
a quiet machine; they passed even so). Since the M3 review (a) drives the `Browser` facade itself
(its settings in a scratch file, a listener's model, `open`, the rows on screen, `service()` on the
16 ms drain) instead of the listing alone, and (c) gates that Main carried the previews (Out 2's
identity says nothing if no preview sounded). The run after the fixes (2026-12-19, full grid, 2
jobs, load average 4.40, so the timed rows are void as well; all passed): (a) longest gap 17.5 ms,
40 batches of at most 256 in 642 ms, longest `Browser::service` 2.6 ms, 278 info lines read, no
allocation on the audio thread; (b) worst 12.6 ms header unread and 13.4 ms header read (8 trials
each, median 12.2 ms, page cache 0 % left); (c) 42 previews sounded on Main, steals 0, Out 2
bit-identical, no allocation. The first run's table:

| Row | Measured | Gate |
|---|---|---|
| (a) longest gap between 60 Hz frames while 10,000 files list | 17.6 ms | ≤ 20 ms |
| (a) allocations on the audio thread meanwhile | 0 | 0 |
| (a) largest batch; time to list; longest drain | 256; 642 ms in 40 batches; 2.2 ms | ≤ 256; reported |
| (b) click to first non-zero sample, header unread, page cache dropped (mincore: 0 % left) | worst 23.0 ms, median 12.2 ms (3 trials) | ≤ 50 ms |
| (b) the same with the header already read | worst 23.2 ms (3 trials) | ≤ 50 ms |
| (c) steals with 64 held voices and 21 previews started and stopped | 0 | 0 |
| (c) Out 2 against a run without previews | bit-identical | bit-identical |
| (c) allocations in `processBlock` across the previews | 0 | 0 |

**M5 (2026-12-19, the order keys and the 1 ms drain budget; `AgateMeasure browser --quick`, 12 runs,
each started at load average 1.8 or less (0.35 to 1.78), governor powersave; all
passed):** (a) longest gap 17.10 to 17.27 ms against 20; time to list 113 to 337 ms; longest
`Browser::service` 1.28 to 3.05 ms; largest batch 256; no allocation on the audio thread. A 4 ms
budget tried first failed (a) at 20.15 ms (load average 2.42): a frame waits for the drain, so the
gap is the frame period plus the drain. The M4 figure, 22.5 to 23.5 ms (then put down to battery power; the machine is a desktop), came from the
merge's name compares growing with the list.

The rig: a 48 kHz, 512-sample audio thread paced by the wall clock with allocations counted on it;
the message thread's 60 Hz frames and 16 ms drains on one thread as JUCE runs timers; (b)
`fdatasync` then `posix_fadvise (POSIX_FADV_DONTNEED)` per file, checked with `mincore`, Linux
only. Where the cache can't be dropped (other systems, a temporary folder on tmpfs) the row for the
pages left says not gated and why; the 50 ms limit still holds there, on a warm read, the easier case.
The load rule in (b) (#77, Settled 106): load only makes a preview later, so a reading within 50 ms
counts at any load. One over it is a failure at a load average of 2 or less (or an unknown one, as on
Windows); above 2 it is taken again up to three times, 2 s apart, and is then void: shown, not gated.
Previews that never sound and allocations on the audio thread fail at any load. Checked 2026-12-25
with temporary hooks: a 60 ms delay in `previewFile` fails both rows (67.7 and 66.4 ms) with the load
set to 0.5 and to 2.0, and reads void after four readings at a real load of 5.6; a preview
that never starts and an allocation per block fail with the load set to 9. Listening renders: `.cache/agate/listening/browser/`.

## Implementation (M1)

The `.agate` reader and writer as built in M1 part a (`AgateDocument.{h,cpp}`, `Json.{h,cpp}`,
`Fingerprint.{h,cpp}`, `SessionDocument.{h,cpp}`, `SampleFiles.{h,cpp}`; the data model and its
helpers are `../dsp/engine/Instrument.h` and `InstrumentModel.{h,cpp}`), tested in `tests/formats/`
(`AgateTests_formats`). **Agate's design** throughout, each with the alternative not taken.

- **Unknown data lives in bags.** Each struct that maps to an object with an open set of keys
  (instrument, meta, voice, sample, group, zone, slot, flex, quick, ui) has an `UnknownProperties`
  bag of `{ within, key, json }`: the sub-object's path inside the struct, the key, the value as
  compact JSON. The writer emits an object's known keys, then the bag entries of that `within` in
  the order read; a bag entry whose key is a known key (a wrong type, an unknown name) is written in
  the known key's place instead of the field. `extensions` is a bag of its own. Rejected: keeping
  the parsed tree beside the struct (two truths to reconcile on every edit).
- **Optional members.** The writer emits every member of the tables above except those absent when
  unused (`container`, `info`, `offsets` at 0, `xfade` at 0, a zone's `roundRobin` at 0, `random`
  at 0–1, `flex`, `slice`, each rule at its default, `keySwitch.latched` when none); a stand-in
  keeps an absent object present.
- **Clamping and repair** is the instrument area's `engine::validate`: the ranges of the engine's
  tables; `lo > hi` swapped; a zone's points ordered `start ≤ anchor < end`, fades and the loop
  crossfade within their segments; empty or duplicate IDs re-drawn; more than 512 groups, 24 slots,
  4 CC rules or 128 curve points dropped. It is idempotent (`[model]`: a second pass reports
  nothing). Dangling references (a zone's sample, a slot's scope, `ui` IDs) are kept and reported,
  never removed, so a re-save loses nothing.
- **Deterministic loading.** IDs a load re-draws come from a `juce::Random` seeded with the
  document's XXH64, so the same bytes always load to the same instrument.
- **Duplicate keys** follow JSON's last-wins: a later scalar replaces the earlier, a later array
  replaces the whole array, a later object merges member by member.
- **The load report** groups items by `(code, what)`: `what` is the key name for the reader's items
  and the schema path (`groups.zones.loop.end`) for validation's; `where` is the first occurrence's
  path. Codes: `unknownKey`, `missingVersion`, `newerVersion`, `idRedrawn` (info); `clamped`,
  `rounded` (a fraction where an integer belongs), `reordered` (approximated); `unknownValue`
  (unsupported); `wrongType`, `droppedItem` (a non-object in an object array), `dropped` (beyond a
  limit), `danglingReference` (error).
- **Refusals** are the only failures: not JSON (with line and column), trailing text, more than
  64 MiB, nesting deeper than 64, invalid UTF-8, no `"format": "agate"`, or `minReaderVersion` (else
  `version`) above 1. A missing `version` reads as 1.
- **Strings:** `\u0000` and unpaired surrogates become U+FFFD on read (JUCE strings end at NUL);
  output escapes `"`, `\` and control characters only.
- **Globals helpers:** `globalIds()` lists the 21 parameter IDs in parameter order;
  `globalValue` and `setGlobalValue` map them onto `engine::Globals` (`polyMode` as its choice
  index) for the processor's preset load.
- **Saving** writes through `juce::TemporaryFile` and replaces the target only once the whole text
  is written. `stampGenerator` sets `meta.generator` to Agate and `AGATE_VERSION_STRING`; the caller
  stamps before a save, so a document read and re-saved unchanged stays byte-identical.
- **Bag lookups are indexed** (`UnknownProperties` keeps a map from `(within, key)` to position): a
  hostile document with 100,000 unknown keys in one object read in 21.5 s with a linear search and
  in 0.22 s with the index (**measured** 2026-12-03, Release, this machine); 50,000 alternating
  stand-ins and replacements behind 50,000 unknown keys read in 0.21 s. Erasing a stand-in costs the
  entries after it, so it stays cheap when the stand-in is the newest entry.

**Gate 10 as built** (**measured** 2026-12-03, `AgateTests_formats`, Release):

- `[roundtrip]`: 1,000 generated documents (seeds 1–1,000, `tests/formats/DocumentGenerator.h`:
  every schema field in range, canonical and arbitrary IDs, strings with escapes and non-ASCII,
  unknown keys at every level in 993 of them; 2,028 groups, 12,286 zones, 12,022 slots, 28.8 MB)
  save → load → save byte-identical, the instrument read back equal to the one written, and no
  report item but the injected unknown keys.
- `[fuzz]`: every byte position of a 6,820-byte document truncated (placed against a fault page
  after the data and before it), one bit flipped and one structural byte written: 27,282 copies,
  3,799 accepted, 23,483 refused. Every number replaced by 12 lies (±2⁶³, 10²³, ±10³⁰⁸, 10⁻⁴⁰⁰, −0,
  2³², −1, 2³¹, 0.5, 10⁹⁹⁹): 1,668 copies, all accepted, plus the 12 in `minReaderVersion`, of which
  the 6 above 1 refuse as designed. 30,000 random truncations, flips, lies and noise runs over three
  generated documents: 9,758 accepted, 20,242 refused. Seven hostile shapes (200,000-deep nesting,
  100,000 keys, 20,000 zones, a 1 MB string, a 100,000-digit number, broken escapes with truncated
  UTF-8, alternating stand-ins). No crash and no read outside the input; every accepted copy is
  stable after one save (load → save → load → save gives the same text). The fault pages need
  POSIX `mmap`; on Windows the same copies run without them. A zone `start` lie at the 2⁴⁰ cap
  once left the loop range empty and `std::clamp` undefined, which MSVC resolved differently
  (unstable copies on Windows CI only); validation caps `start` at 2⁴⁰ − 1 and clamps without
  `std::clamp`.
- The whole `AgateTests_formats` suite also ran once built with `-fsanitize=address,undefined`
  (GCC 13, `-fno-sanitize-recover=undefined`, leak checking on): 43 test cases passed, no sanitizer
  report (the fuzz cases took 138 s, 18 s and 11 s there).
- Not measured: the allocation bound (4 × the input size). The reader expands text into structs and
  strings; the bound needs a counting allocator, built with the other parsers' fuzz targets in M3.

## Gates

What each `PLAN.md` gate checks for this area. Numbers marked provisional are set here and
measured in M1/M3; a failed measurement changes the number only with a recorded reason.

| Gate | Check for formats |
|---|---|
| 10 · Formats: round trips | For each of the four import formats and the committed set: `import → export → import` equal on the carried field set (*Round trips*) with the tolerances given there; `Agate → export → import` likewise for SFZ and `.multisample`; `.agate` save → load → save byte-identical for every committed document and for a randomised document generator (1,000 seeds, every schema field); a document with unknown keys at every level and an unknown enum value round-trips them verbatim; older-version fixtures load (from v2 on) |
| 10 · Formats: oracle | Agate's mapping table of each committed library equals its import of ConvertWithMoss's `.multisample` expectation (keys, velocities, roots exact; positions ±1 frame; tune ±1 cent; gain ±0.1 dB), apart from disagreements recorded here with a reason (not run in M3: ConvertWithMoss could not execute here); FluidSynth renders of the feature bank gated (pitch ±2 cents, level ±1 dB at 50/200/1000 ms; four rows held by name, Settled 60), FluidR3 reported |
| 10 · Formats: reports | Every `unsupported` item in the generated feature files appears in the load report exactly once per kind with its count; no item is silent (a test compares the report to the list of unsupported opcodes, generators and elements in this file) |
| 10 · Formats: robustness | The parsers never crash, never read outside a chunk or entry, never allocate more than 4 × the input size on the fuzz seeds and on truncated, bit-flipped and size-lied copies of every committed file (one copy per byte position for files under 4 kB, 10,000 random positions above); SFZ instead within 40 × (parse) and 256 × (import) the input plus a fixed allowance, with caps on includes, expansion and regions (Settled 51, 65); zip names with `..`, absolute paths, or names Windows cannot hold are refused, and a deflated entry above 100 × its compressed size (Settled 52, 54) |
| 10 · Formats: cost (provisional) | Importing the committed `virtuosity_drums` subset (≈ 400 `.sfz` files with includes) parses at ≥ 20,000 regions per second on one core; an import never runs on the audio thread (`AllocationTests`-style check on the audio callback during an import) |
| 11 · State: relocation | Save an instrument and a host session; then (a) move the session's folder and the samples together: every zone resolves by relative path; (b) move the samples elsewhere and add that folder to the search: every zone resolves by fingerprint; (c) rename the sample files: every zone resolves by size and hash; (d) replace one file by a different recording with the same name: it is marked *changed*, never used silently; (e) delete one: the instrument loads, its zones are silent and marked, and a re-save keeps the reference unchanged. 100 % in (a)–(c), on Linux, Windows and macOS (path separators, case) |
| 11 · State: embedding | With `embedSamplesInSession` on: save → load in a fresh instance → every sample's full-file XXH64 equals the original's; the session blob size is within 1 % + 4 kB of the sum of the samples; with it off the blob holds no audio (≤ the document size + 8 kB) |
| 11 · State: robustness | A truncated or corrupted session blob leaves the current instrument untouched and reports; a session from a newer schema follows *Compatibility* |
| 11 · State: relink cost (provisional) | Listing 10,000 files for a relink search ≤ 2 s on an SSD; the search runs off the message thread (the editor misses no frame, Gate 13's rule) |
| 13 · Browser | *Browser back end* (a), (b), (c); header reads for the info line: listing an SFZ, SF2, `.multisample` or `.dspreset` entry reads at most its first 1 MiB (SF2: the `pdta` list via the RIFF offsets) and never the sample data |

**Gate 10 for `.multisample` and Gate 11, as built** (**measured** 2026-12-19, `AgateTests_formats`
and `AgateTests`, Release, Linux):

- **Reports:** the feature file's `unsupported` items are exactly `unsupported select`,
  `unknownAttribute sample@foo`, `unknownElement multisample/sample/bar`, once each with count 1.
- **Robustness:** 66,512 imports of mutated copies of Toy Xylophone, the feature file and a
  deflated copy of it (every truncation within 4 kB of the end and 1,000 others; 10,000 random
  bit flips and every byte of the last 4 kB; each size and offset field of the directory, the
  local headers and the end record set to 0, 1, 2³¹ − 1, 2³² − 2, 2³² − 1, the file size and one
  more; one mutation at every byte of each XML, wrapped again), each placed against a guard page:
  no crash, no read past the end; 19,274 refused. Allocation: at most 3.40 × the input on inputs of
  4 kB and more; below that a fixed cost of at most 862 bytes above 4 × the input (the refusal's
  message, the empty instrument), allowed up to 4 KiB in the test. A deflated entry that inflates
  far (a zip bomb) is bounded by its declared size and the 16 MiB cap on `multisample.xml`, not by
  4 × the input. Names with `..`, a leading `/`, a drive letter or a backslash refuse the archive.
- **`.agatepack` and the embedded state** (added after the M3 review, `[pack][gate10][fuzz]`,
  2026-12-19): truncations, 2,000 bit flips and every size and offset field lied, each copy against
  a guard page: 3,205 pack reads (1,128 refused) and 3,115 state reads (1,130 refused), no crash, no
  read past the end, at most 2.75 × and 2.97 × the input allocated (inputs of 4 kB and more; the
  fixed excess on small inputs at most 173 bytes). A deflated entry of 32 MiB of zeros (a 32 kB
  bomb) and a `multisample.xml` of whitespace that inflates past 100 × are refused before inflating,
  and the extracted cache stays empty.
- **Gate 11:** relocation (a)–(e) and the relink cost under *Relink*, *As built*; embedding sizes
  under *Host session state*, *As built*: a fresh instance with the originals moved away plays
  every sample from the state, each cache file's full XXH64 equal to the original's, each key
  bit-identical to its source; a second save and a save after reloading give the same bytes.
  Robustness: seven truncations and five flips of structure (end record, directory, `session.xml`,
  `manifest.json`) and four truncations of the plain form leave the instrument and the state as they
  were, with `lastStateReport()` failed; a damaged sample entry loses that sample only
  (`notRestored`). A document of a newer `version` loads with `newerVersion` and keeps its text; one
  needing a newer reader is refused and its text kept.

**Gate 10 for SFZ, as built** (**measured** 2026-12-19, `AgateTests_formats`, Release, Linux; the
material under *Test material*, `tests/data/formats/sfz/`):

- **Material:** 886 kB of text with each set's CC0 licence beside it, the folder layout the
  includes need kept: ganjo (`ganjo.sfz`), cowsynth (17 `.sfz`), sfztemplates (2), Virtuosity's
  `Programs/` closure of `01-basic-kit` and `02-full-kit` (397 files, 636 kB), Frankensnare's
  closures of `05-14x5maplebrush`, `13-20x6poplarbrush`, `30-zigguratlev2` and `99-extras` (77 kB;
  `<master>`, `<curve>`, `off_by`, `_onccN`, `seq_length`); upstream commits ganjo `ccff5cd5cd3b`,
  cowsynth `5a5b5afc2dab`, virtuosity_drums `9f04cf9a7345`, frankensnare `9151c2d79fcb`, sfztemplates
  `1d5c851615f3`. The feature set (`sfz/feature/`, 56 kB) is written by
  `tests/data/formats/generate_sfz.py`: `feature.sfz`, two includes, two 0.25 s 48 kHz tones (one
  with a `smpl` unity note and loop) and `expected-report.txt`.

- **Round trips:** import → export → import equal on the projection (*Round trips*, SFZ) for the
  feature file, ganjo, cowsynth baggy and fancy pad, Virtuosity basic and full kit (1,676 and 5,556
  zones) and four Frankensnare programs; a second export of the re-import projects the same again.
  Agate → export → import over 40 generated instruments (2–6 groups of 1–8 zones; filters, velocity
  curves, rules, triggers, choke, voices, loops, crossfades by velocity and CC, round robin,
  random ranges, envelope and cutoff offsets, macro, CC, velocity, LFO-with-Via, inverted-level and
  constant-pitch slots) equal on the projection, with no export item but `info`. `writeSfz` with
  *Collect samples* copies both WAVs into `<Name> Samples/` and the copy reads back equal.
- **Reports:** the feature file's load report equals `expected-report.txt` (52 lines written from
  the mapping table: 25 `unsupported`, 19 `approximated`, 4 `info`, 4 `error`), every `(code,
  what)` once with its count and nothing else. The export report lists drive, LFO 4, zone fades,
  mute/solo, release velocity and an aftertouch → drive slot (`[export]`).
- **Robustness:** 2,704,756 imports (`AGATE_SFZ_FUZZ=full`, 531 s at load ≈ 6): each of the 472
  committed `.sfz`/`.sfzh` files truncated, one bit flipped and size-lied (cut and padded with NUL
  to its length, as a torn write leaves it) at every byte position for the 443 files under 4 kB and
  at 10,000 random positions for the 29 above, each copy imported alone (includes refused, samples
  unread) with its last byte against a page that faults: no crash, no read past the text, no
  refusal (SFZ has no invalid file, only reported text). The default run takes one position in 16
  and one damage per position (57,038 imports, 11 s). Hostile shapes: a doubling `#define` chain
  (stopped by the 64 KiB value cap), a self-including file pair (cycle and depth guards), a group of
  20,000 opcodes over 100,000 regions (stopped by the 4 Mi inherited-definition cap; before the cap
  and the per-level index it grew as the product of both). The `[sfz]` cases (default fuzz run
  included) also passed in a build with `-fsanitize=address,undefined` (GCC 13,
  `-fno-sanitize-recover=undefined`, leak checking on): no sanitizer report, 163 s.
- **Allocation — fails the 4 × text:** cumulative bytes allocated (the counting allocator counts
  every `new`, not the peak) reach 29.5 × the input in the parse and 159 × in the whole import
  (inputs of 4 kB and more; the worst both small cowsynth and feature files), and 98–115 × over the
  Virtuosity kits (1.0 MB of text with includes: 99.5 MB allocated, 8,902 regions). SFZ is the
  densest text of the four formats: `key=60` is 6 bytes and becomes a definition of 72 bytes, and
  a region of 30 bytes becomes a zone of several hundred plus validation's own scratch (25 % of the
  import's allocations in a DHAT profile, `engine::validate`). What the test gates instead
  (provisional, `[fuzz]`): parse ≤ 40 × input + 16 KiB and import ≤ 256 × input + 64 KiB for every
  fuzz copy (worst margins 11.5 kB and 29 kB; both × 1.5 under MSVC's library, whose containers grow
  by 1.5 ×, Settled 103), plus the caps above for the blow-ups a linear bound
  cannot see. Two allocation sinks found by DHAT were fixed on the way: the velocity curve copied
  its point map at each of 127 velocities per region (950 kB of the feature file's 2 MB) and is
  now built once per distinct curve; `<curve>` breakpoints are built once per index.
- **Cost (provisional; void):** the Virtuosity subset (01 and 02, 10,578 regions parsed) parses at
  786,739 regions/s and imports with its samples missing at 82,487 regions/s, best of 5 on one core;
  the 1-minute load average was 4.24, above 2, so the figures are void (`[cost]` checks ≥ 20,000
  only at a load of 2 or less and warns otherwise; Windows has no load average, so it is void there,
  Settled 103). After the M3 review's limits (2026-12-19):
  761,007 and 82,812 regions/s at load 4.20, void as well; the first valid run (M5 verify, 2026-12-19, load 1.21, core 4: `taskset -c 4 AgateTests_formats "[cost]"`) parses 784,610 and imports 85,804 regions/s, a pass; the default fuzz run gives the same
  worst ratios (parse 29.1 ×, import 158 ×, margins −11.6 kB and −30.2 kB against the bounds).
- **What the allocation rows count:** `myzel::testing` counts `operator new` only. JUCE's
  `HeapBlock`, `MemoryBlock` and `String` storage allocate through `malloc`/`realloc`, which the
  counter does not see, so a buffer the zip reader or a WAV reader grows that way is outside every
  allocation row of Gate 10 (the M3 review). The sizes such buffers reach are bounded by the checks
  above (declared sizes, the inflate ratio, the per-file caps) rather than measured. Rejected: an
  interposed `malloc` (not portable to the Windows and macOS runs).

## Proposed changes to PLAN.md

Applied in the M0 integration (2026-12-02); item 4's scope, 5's choke, 6's note polyphony, 8's
pitch tracking, 9's curves and 10's velocity curve are in the engine's NOTES with their semantics.

1. **Fingerprint** (*Formats*: "a hash of the first 64 kB"). Make it size + XXH64 over the first
   and the last 64 KiB, as a 16-digit hex string. Equal-length takes that begin with the same
   silence collide on the head alone; the tail costs one more read; JUCE's JSON reader cannot hold
   a 64-bit number.
2. **Session embedding** (*Formats*: "CLAP's `state-context` lets project saves embed and preset
   saves not"). clap-juce-extensions at the pinned commit has no `state-context`. Replace with:
   "*Embed samples in the session* is an instrument setting, off by default; it applies to every
   state the host asks for (no wrapper tells project saves from preset saves). If a later wrapper
   exposes `state-context`, preset saves skip the samples."
3. **LV2 paths** (*Formats*, *Open* 6). JUCE 9.0.5's LV2 wrapper does not use `state:mapPath`
   (it stores the state as one base64 string). Close *Open* 6: the fingerprint relink covers LV2;
   the manual says so; the Ardour rename case stays in the M5 host runs.
4. **Matrix scope** (*Engine*, Mod matrix). Add an optional group scope per slot ("this slot
   applies to voices of group G"), so imported per-group CC modulation (SFZ `*_onccN` under one
   `<group>`) maps without inventing groups or losing it; still 24 slots.
5. **Choke** (*Engine*, Group: "choke class"). Make it directional: a class and a list of classes
   that stop it, with a fade time or release. SFZ `group`/`off_by` and Decent Sampler's tags are
   directional (a closed hi-hat stops the open one, not the reverse); SF2's exclusive class is the
   symmetric case.
6. **Note polyphony** (*Engine*, Group). Add a per-key voice limit with SFZ's velocity self-mask
   (`note_polyphony`, `note_selfmask`): the open pianos (Salamander's SFZ, Osiris) rely on it for
   repeated notes and pedal build-up.
7. **SF2 scope** (*Formats*, Import table: "presets as groups"). Change to "one preset per
   instrument; its preset zones as groups; the browser lists a bank's presets".
8. **Zone pitch tracking** (*Engine*, Zone: "pitch tracking on or off"). Make it an amount
   (0–200 %): SFZ, SF2, Decent Sampler and Bitwig all store a continuous key track.
9. **Envelope curves** (*Engine*, Envelopes: "DAHDSR with an attack curve"). A curve for attack,
   decay and release: SF2 decays and releases are linear in dB, ARIA and Decent Sampler have decay
   and release curves.
10. **Velocity curve** (*Engine*). An amplitude velocity curve per instrument (presets plus
    breakpoints): SFZ `amp_velcurve_N` (in seven of the nine CC0 libraries surveyed) and SF2's
    concave default need it.
11. **Pack limits** (*Formats*, `.agatepack`). State the v1 limit (< 4 GiB, < 65,535 entries; no
    Zip64 in JUCE's reader or writer) and that packs are read in place, not unpacked.
12. **Gate 10** (*Gates*). Add: ConvertWithMoss's outputs are committed as expectations (no Java in
    CI); FluidSynth renders as a second SF2 oracle; parser fuzzing; load-report completeness.
13. **Name** (*Open* 1, *Settled* 3). Record the web screen: no music-software conflict for Agate;
    a live US class 9 AGATE mark for energy storage (FranklinWH); registers unchecked. Replace the
    fallback Geode (MeeBlip Geode, a hardware synth) with another name if a second fallback is
    wanted; Galena stands.
14. **Content** (*Content*). Add VCSL (CC0, supersedes VSCO 2 CE) and Osiris Piano (CC0) as
    candidates; record Salamander as CC BY 3.0 with its attribution text and VSCO 2 CE's readme
    requests (credit, no direct resale).
15. **References.** Add the sources of this file's table that `PLAN.md` lacks: SoundFont 2.04
    specification; FluidSynth's SF3 loader; sfzformat's `syntax.yml`; sfizz's parser; the xxHash
    specification; CC BY 3.0 legal code; the content repositories and archive.org item.

## Not verified

- Whether ConvertWithMoss 21.0.0 runs on this machine (downloaded, not run); its format names and
  the details of its `.multisample` writer (`README-FORMATS.md` not read).
- How FluidSynth scales `initialAttenuation` against the specification's centibels; the SF2
  specification's concave transform formula (§9.5 not read in full).
- The `smpl` chunk's loop-end convention (inclusive assumed).
- Bitwig's key and velocity fade semantics (width inside the range assumed; ConvertWithMoss not
  run in M3 either, so still unchecked against another reader).
- Decent Sampler's auxiliary output target names; `.dslibrary` beyond a user's statement; the
  `<modulators>` and `<effects>` details (not mapped in v1).
- How often each host calls `getStateInformation`; the size at which embedded sessions become
  a problem in Ardour, Bitwig and Reaper.
- Gate 11 relocation on Windows and macOS (separators, case-insensitive file systems): run on
  Linux only; the cache folders on those systems are written from the documentation.
- The relink listing on a slow or network disk, and on a tree of 100,000 files.
- FluidR3's own COPYING file (only Debian's copyright summary read).
- Any trademark register; the EU and German registers in particular.
- Whether Versilian's "2.1.1 Community Edition" on the web page and the GitHub 1.1.0 SFZ release
  are the same sample set.
