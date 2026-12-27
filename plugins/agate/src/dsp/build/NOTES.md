# Build: drops, Quick, Record and Drag MIDI

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The operations that build an instrument from files and from the Record input (`PLAN.md`, *Two
depths*, *Browser*, *Map*; Settled 2): the five drop targets, Quick's four modes and its slicing,
the record path and Drag MIDI. They are operations on the instrument data, run on the message
thread, which the editor calls from M4 and the browser's *Send to* from M3. The analysis they ask
for is the analysis area's (`../analysis/NOTES.md`); the instrument data is the engine's
(`../engine/NOTES.md`, *Data model*); the spelling of what they store is the formats'
(`../../formats/NOTES.md`, *Quick and slices*).

| File | What |
|---|---|
| `Operation.h` | the frame: `EditTarget`, `AnalysisPort`, `Mailbox`, `Context`, `Operation`, `finishedOperation` |
| `ClientPort.h` | `AnalysisPort` over `analysis::Client`; `sharedAnalysisService()` with every stage |
| `Samples.h` | a file into the sample table: probe, add once, drop unused |
| `Mapping.h` | slice key sequences, natural name order, counts for notes |
| `Drop.h` | the five drop targets: the operation, and the pure assembly functions the tests call |
| `Quick.h` | Quick as a view: which instruments read as Quick, mode switches, the slice set, *More* |
| `QuickSlicing.h` | slicing the Quick sound (onset job, then the slice set), and the mode switch that needs it |
| `RecordBuffer.h` | the recorder on the audio thread |
| `Record.h` | the record operation: take, WAV file, pitch job, Classic |
| `SliceMidi.h` | Drag MIDI's Standard MIDI File |
| `ZoneAnalysis.h` | analysis on existing zones: Find root key, Auto-loop (next candidate), Crop, Normalise; Crop to new file |
| `FlexRender.h` | Render Flex and Live Flex as operations |
| `../../plugin/InstrumentBuilder.h` | the processor's binding: undo steps, the shared analysis, the record timer |

## Operations

Every operation is asynchronous, reports progress (0…1, 1 once finished), can be cancelled, and
ends in **one** `InstrumentEdit` (the whole instrument before and after) or none:

- **Start** functions (`startDrop`, `startSlicing`, `startModeSwitch`, `RecordOperation::start`)
  return a `shared_ptr<Operation>`. Its owner keeps it alive; callbacks hold weak references, so
  dropping it abandons the work. A synchronous edit or a refusal is a `finishedOperation` with the
  same interface, so the editor handles every case one way.
- **Threads.** File reads and writes run on the context's `io` pool (one thread per builder); jobs
  run on the analysis service's workers. Results come back through the `Mailbox`, which runs
  closures on the message thread: through `MessageManager::callAsync` in the plugin, through
  `deliver()` in tests (no message loop runs there; `JUCE_MODAL_LOOPS_PERMITTED=0`).
- **The edit** is built at the end from the target's *current* instrument, not the one at the
  start, so edits the user made meanwhile stay; the drop adds its group to whatever is there then.
  In the plugin, `InstrumentBuilder` makes it one `juce::UndoableAction` whose perform and undo
  each call `AgateProcessor::setInstrumentData`.
- **Notes.** A finished operation carries notes for the user (files skipped, slices without a key,
  roots unconfident); they are added before it finishes, so `onFinished` sees them.
- **No empty steps.** An operation whose work changes nothing (a zone job whose every zone was
  edited meanwhile) finishes `done` without an edit (`finishUnchanged`); so does a commit whose
  result equals the instrument it was made from.
- **Loads win** *(M2 review, Settled 34)*. `EditTarget` reports a load generation and whether a
  load is pending. An operation keeps the generation it started under; its commit fails, changing
  nothing, while a load is pending or after one applied. In the plugin, undo and redo refuse over a
  load and the history is cleared when a file or session document applies.
- **Before a commit** *(M4)*. `Operation::commit` calls `EditTarget::aboutToCommit()` before it reads the
  current instrument: the plugin's builder forwards it (`InstrumentBuilder::beforeCommit`) to the editor, which
  ends a drag in progress there, so the drag's step lands first and the operation builds on it
  (`src/ui/DESIGN.md`, *The editor model*).
- **Chained jobs** *(Settled 38)*. `startZoneAnalysis (…, after)` waits for a running operation
  (`Operation::afterFinish`) before it submits; `InstrumentBuilder::analyseZones` passes the newest
  running zone job whose zones overlap, so a second Auto-loop press takes the next candidate.

The plugin's binding and every call the editor makes: `../../plugin/OPERATIONS.md`.

**Deviation from `../analysis/NOTES.md`, *The drop pipeline*:** that section has the message thread
create the zones at once with provisional values and a *pending* mark, then fill them per file.
Here the zones appear once, at the end, in one edit (the task's "one undoable Instrument edit at
the end"). A provisional display during the drop is the M4 editor's to draw from the operation's
progress; the data model has no pending mark. Recorded under *Provisional*.

## Drop targets

A dropped **folder** becomes its audio files on the io thread first (`audioFilesIn`: subfolders
included, hidden files not, natural order of the path below the folder, at most 2048 with a note);
a drop of one folder is named after it (*Optimized: Strings*).

A drop fills the instrument's only group when the instrument is empty (one group, no zones), and
otherwise lands in a **new group** at the end, named after the files' common folder or the single
file, tinted by its index (`docs/mocks/06-a-drop.png`: "into a new group"). Files JUCE cannot read
are skipped with a note; none left fails the drop. Slice and Zone per note take the first readable
file and note the rest. Every target ends with `engine::validate`.

| Target | Analysis | Zones |
|---|---|---|
| **Chromatic** | none (the header only, read on the io thread) | one key per file from the start key (default C2, 36), in natural name order (`naturalLess`: "Kick 2" before "Kick 10"); root = the key; the header's loop and one-shot applied; files past key 127 left out with a note |
| **Optimized** | pitch, loudness, crop, loop per file; the level envelope (below) | roots from header, name or analysis in the user's order (`analysis::chooseRoots`); several files on one root become velocity layers by loudness (`layerStack`); key ranges to the midpoints (`chromaticKeyRanges`); gain balanced per stack to the target loudness, the stack's own balance kept (`normaliseLevels`, `keepStackBalance`); crop and fades (`applyCrop`); the header's loop, else an auto-loop for files that sustain |
| **Velocity stack** | loudness | every file on the drop key (default 60), velocity ranges by loudness |
| **Slice** | onsets | the slice set from key `quick.slice.startKey` (default 36) and the Slice settings; an empty instrument becomes Quick in Slice mode; Flex per slice off, Follow tempo at the file's tempo |
| **Zone per note** | `analysis::zonePerNote` on the io thread | one zone per note found, with its crop, fades, root, key range, velocity layer and round-robin place; notes without a confident pitch on the drop key (default 60) |

**Chromatic needs no analysis.** `../analysis/NOTES.md`'s table gives Chromatic a root-key job and
midpoint ranges; that row describes what Optimized does here. The task and the mock define
Chromatic as one key per file from a start key ("One key per file from C2. Loops from the file
headers"), which needs no job. Recorded under *Provisional*.

### Sustain: when Optimized auto-loops

A file is looped when all hold:

1. the loop job found a candidate;
2. the pitch job found a stable part of at least 0.3 s, and the tail after it (to the crop end) is
   no longer than the stable part;
3. its level falls by at most `maxSustainDecayDb` = **6 dB** from the first to the last quarter of
   the stable part (power means over each quarter of a 50 ms RMS envelope).

No job reports the level over time, so the drop reads each file once more on its io thread for the
envelope (Optimized with auto-loop only). Unpitched files are never auto-looped. The candidates' NCC
is amplitude-normalised and does not see decay, so it cannot be the rule.

Measured on the corpus (`AgateTests "Drop: the decay check tells sustained notes from decaying
ones"`, 2026-12-18), the fall over the stable part:

| File | Stable part | Fall |
|---|---|---|
| vsco-LLVln_ArcoVib_G4_f | 2.88 s | −1.1 dB |
| vsco-ViolaEns_susvib_B2_v2_1 | 2.88 s | 0.9 dB |
| vsco-PSBassoon_A#1_v2_1 | 2.88 s | 1.3 dB |
| vsco-Sum_SHTrumpet_sus_C3_v1_rr1 | 2.88 s | 0.4 dB |
| vsco-Sum_SHTrumpet_sus_C3_v3_rr1 | 2.88 s | 0.3 dB |
| vsco-UR1_C3_f_RR2 (upright piano) | 1.72 s | 15.6 dB |
| nsynth-guitar_acoustic_010-024-075 | 0.91 s | 13.9 dB |
| nsynth-keyboard_acoustic_004-026-100 | 2.53 s | 15.4 dB |

The sustained notes fall by at most 1.3 dB, the decaying ones by at least 13.9 dB: 6 dB sits in a
wide gap. Eight files are not a calibration; the VSCO sustained holdout is the next check.

## Quick

Quick is a view of a one-group instrument (Settled 2; `PLAN.md`, *Two depths*). `quickView` decides:

- **Reads as Quick** when the instrument has one group whose zones all play one sample and are either
  at most one plain zone or all slices (`zone.slice` set). This is stricter than "one group": a
  one-group instrument of several plain zones (a Zone per note drop, a velocity stack) is a mapped
  instrument and opens in the full view, since Quick shows one sound.
- **The mode** comes from the zones (slices: Slice; a one-shot zone: One Shot; else Classic) unless
  `quick.mode` is Record. `quick.mode` keeps the last mode chosen for an instrument whose zones
  cannot tell (an empty group).

### Switching never converts destructively

Classic and One Shot share the sound's zone: the switch flips its `oneShot` flag and nothing else.
Slice and the plain zone cannot both play, so the switch **stashes** the inactive mode's zones in
the Quick settings' preserved members, in the `.agate` zone spelling, compact:

| Key | Holds | Written |
|---|---|---|
| `quick.classic.zones` | the plain zone (Classic or One Shot), while in Slice | entering Slice |
| `quick.slice.zones` | the slice set, while in Classic or One Shot | leaving Slice |

Each is restored on the way back and removed then. *(M2 review, Settled 39)* Slicing from Classic
re-slices the stashed set when it is on the same sample, so the slices keep their edits by index. `QuickSettings::unknown` keeps them (`within`
"classic" or "slice", key "zones"), so every reader writes them back verbatim and they survive a
save (tested through `writeDocument` and `readDocument`). The table's sample is kept while a stash
quotes it (`dropUnusedSamples`). Slice from a plain zone with no stash on the same sample needs
slicing: `switchMode` says so (`needsSlicing`) and `startModeSwitch` runs `startSlicing`, which
switches. Classic from slices with no stash starts a plain zone over the whole sample, root 60.
Record changes no zone; it only sets the mode.

Rejected: an in-memory stash (lost on save, so a session reopened in Slice has no Classic zone);
silent zones in the group (no zone mute field; it would break *reads as Quick*); a second, muted
group (breaks the one-group rule). Formats should list the two keys as known (*Proposed changes*).

**More** (`openAsInstrument`) is the identity on the data: it sets `ui.view` to Map and nothing
else. A one-group instrument that reads as Quick opens in Quick again (the editor's choice in M4).

### Slices

`makeSlices` builds one zone per marker up to the next (the last to the sound's end): keyed from the
start key by the key mode (chromatic, white or black keys; `keySequence`), root = key range = that
key, `oneShot` for *To end*, fades from the settings in seconds (each at most half the slice),
`anchor` = start, `slice` = its index, named "Slice N". A re-slice keeps each slice's own edits
(level, pan, output, offsets, fine tune, Flex) by index from the old set. `applySliceSettings`
re-keys, gates and fades without moving markers, and **refuses** a start key that pushes slices past
127 (fresh slicing leaves those out with a note instead: the user did not choose them one by one).

Slicing re-reads the sound when its onsets arrive and fails ("The sound changed while it was
sliced") when the Quick view is gone or its sample changed meanwhile (a take recorded during the
job), rather than cutting the new sound at the old one's onsets (Settled 39).

`sliceMarkersFor` takes the slice starts from the analysis area's `sliceStarts` (transients at the
sensitivity, equal divisions or the beat grid, snapped to onsets within ±30 ms;
`../analysis/NOTES.md`, *Slicing*), merges a boundary within 30 ms after the start into it, and caps
the set at 128. Manual keeps the current markers and needs no job. The tempo is the analysis area's
`fileTempo` (acid chunk, "NN bpm" in the name, the length with a number in the name, else the host tempo, else 120).

A fresh slice set's Flex (`sliceFlex`): off, Follow tempo, at that tempo; `tempoSource` acid for the
header, grid for the length rule and the beat method, manual for a name or the host (the enum has no
value for a file name). *(Integration, 2026-12-18)* Never loopLength: the engine derives that tempo from
each zone's own length (`../flex/NOTES.md`, *Speed*), and a slice is not the sound. The first build
stored the length rule as loopLength with the sound's beats; the M2 demo found every slice of the
E-GMD excerpt playing at its own wrong speed (58 onsets rendered for 28 strokes).

## Record

**The recorder** (`RecordBuffer`) captures the Record input bus on the audio thread:

- **Buffer:** allocated when Record is armed, on the message thread: `maxSeconds` × the host rate
  per channel, stereo, `maxSeconds` clamped to **1…300 s** (default 60, `quick.record.maxSeconds`).
  60 s at 48 kHz is 23 MB; 300 s at 96 kHz is 230 MB, the ceiling. Freed once the take is written.
  Rejected: a fixed buffer from `prepareToPlay` (every instance would hold memory it rarely uses).
- **Start:** at once, or when either channel's sample reaches the threshold (`thresholdDb`, −90…0
  dBFS); a 10 ms ring before the threshold is kept, so the attack is not cut.
- **Stop:** on request; at the limit (**overflow** stops the take there: `End::full`, noted to the
  user); when `prepareToPlay` brings another rate (a take keeps what was recorded at the old rate,
  `End::rateChanged`; a waiting one is disarmed).
- **No allocation, lock or wait on the audio thread:** the state is one atomic word, which
  `process` holds busy while it writes; the message thread moves the state only when it is not busy
  (a yield loop of microseconds). Tested with `CountAllocations` around armed, waiting, recording
  and full blocks.
- **Input:** `AgateProcessor::captureRecordInput` reads Record's channels at the start of
  `processBlock`, before the engine writes Main, which shares them (`../../plugin/NOTES.md`,
  *Buses*). A disabled Record bus records silence; arming fails when the bus is off.

**The take** (`RecordOperation`): `poll()` on the builder's 10 Hz timer sees it finish; the io thread
writes a 32-bit float stereo WAV (through a temporary file) to `<document folder>/Recordings/`, or
`~/Music/Agate/Recordings/` without a document, named "Recording YYYY-MM-DD HH-MM-SS.wav" (a free
sibling if taken; NaN, infinity and absurd values written as 0, `../stream/CleanSamples.h`); a pitch job finds its root; the edit loads it into **Classic**:

- an instrument that reads as Quick has its zones replaced by one zone over the whole file and
  keyboard (stashes cleared, unused samples dropped), mode Classic;
- any other instrument gets a new group "Recording" with that zone.

The root is the confident pitch's root and fine tune, else 60 with a note.

## Zone analysis and the files a zone gets

*(M2 integration, 2026-12-18)* The analysis on zones that already exist (`../analysis/NOTES.md`,
*Where the root key comes from*: "*Analyse* on selected zones runs the same jobs on demand"),
`startZoneAnalysis (ids, job)`:

| Job | Request | Writes (unless the user edited that group meanwhile) |
|---|---|---|
| Find root key | pitch, on the zone's region | root and fine tune from `chooseRoots` over the selection, in the user-set order of sources; a zone no source answers keeps its root (Settled 37) |
| Auto-loop | pitch and loop, on the zone's region | the candidate after the one the zone loops on now (start and end equal), wrapping; the first when it loops on none; *play to end on release* stays the user's (M4) |
| Crop | crop, on the whole file (a zone cut too tight grows back); on a slice, or a zone sharing its sample with another, on the zone's own region (Settled 36) | start, end, fades; a loop outside the new range is removed with a note |
| Normalise | loudness, on the zone's region | level, solved on the block powers; `keepStackBalance` gives one gain per key range in a group, set by its loudest zone |

- **Next candidate without state.** The job keeps 8 ranked candidates and a press takes the one
  after the zone's current loop; a loop the user moved by hand matches none, so the list starts
  again, which is the NOTES' "any manual edit of the loop resets the index" without an index to keep.
- **Samples inside a pack, a library or a SoundFont** run every job (Settled 115); names are read from the
  entry or the SoundFont's sample, never the archive (`audioName`). Crop to new file and Render Flex read a
  plain file, so they refuse such a zone with the reason.
- **Edits meanwhile.** The zone as it was at submission is kept; `editedGroups` compares it with the
  zone at the end per field group (root and tune, loop, region, level, ranges), and a changed group
  is left alone. This replaces the per-group edit counters of `../analysis/NOTES.md`, *Results into a
  zone edit*: every edit here is a whole-instrument value, so values show each edit without every
  edit path keeping counters (*Provisional* 11).
- **Crop to new file** (`startCropToFile`): the zone's region with its fades baked in, through the
  analysis area's `writeCroppedFile`, to `<instrument name> Cropped/<zone name> <zone id>.wav` beside
  the document (`~/Music/Agate/Untitled Cropped/` without one; a name already taken, by another
  instance or an earlier crop, gets a numbered sibling, and the file is written as `.part` and
  moved into place); the zone then plays it from 0 with no
  fades and its loop and anchor shifted. A zone whose region, loop, root, level or ranges changed while
  the file was written fails rather than pointing at a stale file.
- **Render Flex** (`startRenderFlex`, `FlexRender.h`): the zone's `[start, end)` through
  `flex::renderFlexFile` on the io thread at `renderSpeed` (the zone's Speed, times host tempo over
  the zone's tempo with Follow tempo and a host tempo, `engine::flexZoneTempo` as the engine
  computes it), to `flex::renderedFileFor` beside the document; then a sample entry for the file and
  `flex.renderedSampleId`, with `flex.renderedLength`, the stretched zone's frames before the
  stretcher's tail (Settled 40). A zone whose Flex, region or sample changed meanwhile fails. **Live Flex**
  clears the id and drops the entry when unused; the file stays on disk (the user may undo).

Tested in `AgateTests "[zones]"` and `"[build][flex]"`, with the real analysis on the corpus.

## Drag MIDI

`sliceMidi` writes the slice pattern as a type-0 Standard MIDI File (one track), 960 ticks per
quarter: a tempo event (the host tempo, else the set's tempo, else 120), 4/4, and one note per slice
on its key at velocity 100, held to the next slice's start (the last to the sound's end). The
position is the slice's offset from the first slice:

- slices with Flex on and Follow tempo: in beats at the set's tempo (they play at the host tempo, so
  beats are what lines up);
- the rest: in seconds at the host tempo (they play at their own speed).

`writeSliceMidi` writes it to `<temp>/Agate/<sound> slices.mid` for the editor to drag out; the
host decides what a drop of a file does.

## In the plugin

`InstrumentBuilder` (`src/plugin`, one per processor, made on first use by `getBuilder()`):

- binds `EditTarget` to the processor (`getInstrumentData`, the host's document, the host's sample
  locations) and commits each edit as one undo step on its `juce::UndoManager`;
- binds `AnalysisPort` to an `analysis::Client` on `sharedAnalysisService()`, one service per
  process with every stage, kept by a weak pointer so its workers stop with the last instance; its
  cache is the browser's, memory over disk (*(M3)* `formats::browser::sharedAnalysisCache()`);
- owns the mailbox (async), the io thread and the record timer;
- passes the host tempo (`AgateProcessor::getHostTempo`, the last block's) to Slice and Drag MIDI.

The undo manager is the builder's until M4 gives the editor one for every edit; then the builder
takes it from there (*Proposed changes*).

## Tests

`AgateTests_build` (`tests/build/`): the area alone with the formats, no analysis code: Quick's
reading, mode switches through a save, *More*, slice settings and refusal, Classic and One Shot,
stashes, samples, operations and the mailbox, the recorder (now, threshold, full, rate change, no
allocation), the take's WAV and Classic load, the record operation with an analysis double, Drag
MIDI.

`AgateTests "[build]"` (`tests/BuildTests.cpp`): every drop target, slicing and the mode switch that
slices, with the **real** analysis service on the committed corpus; the decay rule's figures; the
processor's Record input reaching the recorder before the engine writes; the builder's undo step.

## Provisional

Decided here under the delegated-decisions rule; the alternative is what a later pass may choose.

1. **One edit at the end**, no provisional zones during a drop (alternative: the analysis NOTES'
   provisional zones with a pending mark, which needs a field the data model lacks).
2. **Drops land in a new group** unless the instrument is empty (alternative: into the selected
   group).
3. **Chromatic without analysis**, root = key (alternative: the analysis NOTES' root-key job).
4. **Sustain rule**: the 6 dB decay limit with the stable-part conditions (alternative: an NCC
   threshold on the loop candidate, which does not see decay).
5. **Stashes in the Quick settings' preserved members** (alternatives above).
6. **Reads as Quick**: one plain zone or all slices on one sample (alternative: any one-group
   instrument, as the formats NOTES word it).
7. **Record buffer** allocated at arm, 1…300 s, default 60 (alternative: fixed at prepare).
8. **Recordings folder**: beside the document, else `~/Music/Agate/Recordings` (alternative: the
   user's sample folder from settings, which M3's browser may bring).
9. **Re-keying that does not fit is refused**; fresh slicing leaves the extra slices out
   (alternative: always leave out, with a note).
10. **Drag MIDI timing** by beats for Follow-tempo slices, seconds otherwise (alternative: always
    seconds at the host tempo).
11. **Edits meanwhile by value** (integration): a zone job compares the zone's field groups at
    submission and at the end (alternative: the analysis NOTES' edit counters per group, which every
    edit path, the M4 editor's included, would have to bump).
12. **Next candidate from the zone's own loop** (integration): no index is stored (alternative: an
    index per zone in the builder, lost on save and wrong after an undo).
13. **Folders** expand to their audio files recursively, at most 2048 (alternative: the folder's own
    files only, which misses a library's per-instrument subfolders).
14. **Crop to new file and Render Flex fail on a changed zone** (alternative: apply to the changed
    zone anyway, which would point it at audio made from other settings).

## Not done

- *(Integration)* Zone per note's pitch splits: a whole-file pitch track needs the tracker's d′ matrix
  in chunks (frames × (τmax + 1) doubles: about 3.8 MB a second of audio at 48 kHz), and it changes a
  gated behaviour, so it is tuned on the tune half and measured on a fresh holdout, not switched on
  here.

- Record in the Standalone: its Record bus is off by default like every host's; enabling it there
  is the Standalone wrapper's settings, not checked.
- Zone per note's split inside a legato line needs a pitch track (`analysis::PitchTrack`); the drop
  passes none, so it splits at onsets only.
- The progress of a drop counts jobs, not time; Zone per note reports none until it finishes.

## Proposed changes

- **Formats** (`../../formats/NOTES.md`, *Quick and slices*): list `quick.classic.zones` and
  `quick.slice.zones` as known keys (now kept as unknown, so a load report lists them).
- **Analysis**: a level-over-time figure in a job result (the fall over the stable part) would spare
  Optimized's second read; the *drop pipeline* table's Chromatic row and its provisional zones as
  above.
- **Editor (M4)**: one `juce::UndoManager` for every edit, passed to the builder.
