# Operations: the message-thread API the editor calls

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

Every call the M4 editor (and M3's browser, through *Send to*) makes to change the instrument, as
joined in the M2 integration (2026-12-18) and extended by the M3 one (2026-12-19: loads of every
format, relink, the browser's calls). The behaviour of each operation is its area's
(`../dsp/build/NOTES.md`, `../dsp/analysis/NOTES.md`, `../dsp/flex/NOTES.md`); this page says what
to call, on which thread it runs, how it is cancelled and what lands in the undo history.

## The two objects

- **`AgateProcessor`** (`PluginProcessor.h`) holds the instrument and plays it. Its data calls are
  the whole-value ones: `getInstrumentData()`, `setInstrumentData (instrument, documentFile)`,
  `saveInstrumentFile (file)`, `openInstrument (file, item, name)` and `loadInstrumentFile (file,
  item)`, and `getInstrumentHost()` for loads, the load report, sample locations and stream settings.
- **`Browser`** (`Browser.h`, M3's back end for the M4 sidebar) previews, opens and sends files on;
  its loads and sends are the calls below, nothing of its own.
- **`InstrumentBuilder`** (`InstrumentBuilder.h`, `processor.getBuilder()`, made on first use) runs
  every operation that builds or analyses: drops, Quick, Record, Drag MIDI, the zone jobs, Crop to
  new file and Render Flex. It owns the undo history (`undoManager()`), the io thread, the mailbox
  and the binding to the process-wide analysis service (`build::sharedAnalysisService()`: the five
  stages, `clamp (cores − 2, 1, 4)` workers, the browser's result cache: memory in front of the disk
  cache, `formats::browser::sharedAnalysisCache()`, so a file analysed once, by a drop or by the
  browser, is not analysed again).

Everything on this page is **message thread** unless marked. Nothing here runs on the audio thread:
the audio thread sees an edit only as the next engine snapshot (`../dsp/engine/INTERFACES.md`).

## What every operation shares

An operation returns `std::shared_ptr<build::Operation>` (`../dsp/build/Operation.h`):

| | |
|---|---|
| `status()` | `running`, `done`, `cancelled`, `failed`; `finished()` once not running |
| `progress()` | 0…1, 1 once finished. Drops count probes then jobs; zone jobs average their jobs; writes (Crop to new file, Render Flex, the take) report 0 until they end |
| `cancel()` | idempotent; nothing is committed. Analysis jobs are cancelled (a queued job at once, a running one within 64 frames of its loop or 64k frames of its file read; one finished but not yet delivered arrives as cancelled); io work already running finishes and its result is dropped |
| `error()`, `notes()` | why it failed; what the user should know of a finished one (files skipped, zones left as the user set them, slices beyond key 127) |
| `onFinished` | called once, on the message thread, however it ends |

- **One undo step or none.** A `done` operation that changed the instrument commits exactly one
  `InstrumentEdit` (the whole instrument before and after) as one `juce::UndoableAction` named after
  the operation; undo and redo call `setInstrumentData` with the stored value. A refusal, a failure,
  a cancel, or a job that found nothing to change commits nothing (`finishUnchanged`), so the history
  holds no empty steps; nor does a commit whose result equals the instrument it was built from.
- **Loads** *(M2 review, Settled 34)*. A file or session document that loads replaces everything
  begun before it: an operation finishing while it is pending, or after it applied, fails ("An
  instrument is loading", "Another instrument was loaded meanwhile") and commits nothing; an undo or
  redo step refuses over a load, and the history is cleared once the load applies
  (`InstrumentBuilder::instrumentLoaded`, from `AgateProcessor::instrumentApplied`).
  `InstrumentHost::isLoading()` and `loadGeneration()` carry it. Save refuses while a load is
  pending and otherwise writes the pending edit (`InstrumentHost::pendingEdit()`), its samples not
  yet located taken from their paths (Settled 35).
- **Overlapping zone jobs** run one after another: a zone job on zones a running one covers waits
  for it (Settled 38).
- **Built at the end.** The edit is made from the instrument as it is when the work finishes, not
  as it was at the start: edits the user made meanwhile stay. The builder reads the **latest posted**
  data (`InstrumentHost::latestInstrument()`): an edit that brings new samples applies only once they
  are located on the host's worker, and an operation finishing in that window must build on it, not
  on the instrument before it (found by the M2 demo: a slice drop read back as the empty instrument).
  `getInstrumentData()` returns the same.
- **Ownership.** The builder keeps running operations (`running()`) until they finish; the caller
  may drop its pointer. Destroying the processor cancels them and waits for the io thread (at most
  10 s for a file write in progress).
- **Threads.** File reads and writes run on the builder's one io thread, in order; analysis on the
  service's workers. Results come back through the mailbox (`MessageManager::callAsync`). Where no
  message loop runs (tests, offline tools), `deliverPending()` runs what is queued.

## The calls

| Call | What | Work off the message thread | Cancel | Undo |
|---|---|---|---|---|
| `drop (files, DropSettings)` | the five drop targets (Chromatic, Optimized, Velocity stack, Slice, Zone per note) into a new group, or the empty instrument's; a folder becomes its audio files (subfolders, natural order, at most 2048) | io: folder listing, probe and header per file, Optimized's level envelope, Zone per note's split; workers: the jobs per file | before the edit: jobs cancelled, nothing added | one step, *Optimized: 6 files* (or the folder's name) |
| `setQuickMode (mode)` | Classic, One Shot, Slice, Record; the inactive mode's zones stashed in `quick.*.zones` | Slice without a slice set: the onset job | as `slice` | one step |
| `slice (Slice settings)` | slices the Quick sound (transients, beats, equal, manual); a re-slice keeps each slice's edits | workers: the onset job (none for manual) | before the edit | one step |
| `setSliceSettings (settings)` | re-keys, gates and fades the slice set without moving markers; refused past key 127 | none (synchronous) | n/a | one step |
| `openAsInstrument()` | Quick's *More*: the view only | none | n/a | one step |
| `record()`, `stopRecording()` | arms the recorder (Quick's Record settings); the take is written, analysed, loaded into Classic | audio: capture (no allocation, lock or wait); io: the WAV; workers: the pitch job | `cancel()` before the take ends discards it | one step when the take loads |
| `dragMidi()` | the slice pattern as a MIDI file to drag out; returns the file | none (writes a small file in the temp folder) | n/a | none |
| `analyseZones (ids, ZoneJob, settings)` | *Find root key* (the user-set source order), *Auto-loop* (the next ranked candidate on each repeat; a hand-set loop starts the list again), *Crop* (the file's audible part, 1 ms fades), *Normalise* (each zone, or one gain per stack with `keepStackBalance`) | workers: one job per zone | jobs cancelled | one step; a field group the user edited while the job ran is left as set (below) |
| `cropToNewFile (zoneId)` | the zone's region with its fades baked into a new WAV beside the instrument (`<name> Cropped/`); the zone then plays it from 0 | io: the write | the result is dropped (the file may stay) | one step; fails if the zone changed meanwhile |
| `renderFlex (zoneId)` | Render Flex at the zone's Speed (with Follow tempo, the host tempo now); the file beside the instrument (`<name> Flex/<zone id>.wav`), then the zone plays it as plain audio | io: the render | the result is dropped (the file may stay) | one step; fails if the zone's Flex or region changed meanwhile |
| `liveFlex (zoneId)` | back to the live stretcher (the file stays on disk) | none | n/a | one step |

### Loads, relink and the browser (M3)

| Call | What | Work off the message thread | Cancel | Undo |
|---|---|---|---|---|
| `processor.openInstrument (file)` | the editor's and the browser's Open: any format (`../formats/NOTES.md`, *Import: the entry point*) through the presets kit (`getPresets().manager().loadFile`), so the preset name, baseline and A/B follow; an import's file is its current preset, but Save refuses to write over it (*Save as* gives it a `.agate`) | the kit's reader: `formats::importInstrument`; the host's worker: locate and load the samples | a newer load replaces it (the newest request wins) | none: a load clears the history (*Loads*) |
| `processor.openInstrument (file, item, name)` | one instrument of several: an SF2 or SF3 preset (`item` the phdr record's index), a Decent Sampler library's preset or a pack's document (`item` the zip entry), as `formats::listInstruments` and `browser::Info::presets` list them; named `name` as the current preset, with no file | the host's worker: the import, locate, load | as above | none |
| `processor.loadInstrumentFile (file, item)` | the same load without the presets kit (tests, tools); the session's document becomes the import with the file as its path | the host's worker | as above | none |
| `getPresets().manager().saveCurrent()`, `saveAs (file)` | Save writes the `.agate` it came from; refused for an import ("was imported: save it as an Agate instrument") | none (synchronous write) | n/a | none |
| `drop ({ file }, …)` of one instrument file (any format above, or a folder holding `multisample.xml`) | opens it as `openInstrument (file)` instead of mapping it as audio; the operation finishes at once with no edit: `done`, or `failed` when another load was already pending (Settled 34's commit check refuses even an unchanged commit), while the open is posted either way and, as the newest, wins | as `openInstrument` | n/a | none; the load clears the history |
| `relink (folders, onOutcome)` | Relink steps 2 to 5 (`../formats/NOTES.md`, *Relink*): searches the folders for every missing or changed sample, remembers what it learnt and the folders, and fixes every sample found; `onOutcome` (message thread, once) gets the *changed* offers and the report. Fails while a load or an edit with new samples is pending | its own thread (`relink::Job`): the search, fingerprints, the memory's save | `cancel()` stops the search; nothing is committed or remembered | one step, *Relink samples*, with only the samples found; one whose reference the user changed meanwhile is left; none if nothing was found |
| `acceptRelinkOffer (offer)` | takes a *changed* file for its sample (Relink step 5); the new fingerprint goes into the next save | none | n/a | one step, *Use changed sample* |
| `browser.load (file, item, name)` | Load: an instrument file opens (`openInstrument`); refused for a file of no instrument format | as `openInstrument` | as `openInstrument` | none |
| `browser.addToGroup (file, groupId)` | Load of an audio file onto the selected group: an Optimized drop into that group, the zone on its root key alone; a group gone meanwhile gives a new one and a note | as `drop` | as `drop` | one step |
| `browser.sendTo (files, target)` | *Send to*: `drop` with that target's defaults | as `drop` | as `drop` | as `drop` |
| `browser.preview (file, item)` | previews an audio file, or an instrument's (or a bank preset's) first zone, on the preview voice; never touches the instrument | the preview's reader thread: the import (`formats::importInstrument`), locate, the head of the sample | `stopPreview()`, or the next preview | none |

`formats::importInstrument (file, item)` and `formats::listInstruments (file)` are synchronous and
read files: any thread but the audio thread, never the message thread for a large bank. The
exporters (`writeSfz`, `multisample::exportFile`, `pack::write`) are format functions the editor
runs on a thread of its own until M4 wraps them as operations; they change nothing, so there is
nothing to undo.

**Edits the user makes while a job runs** (`analyseZones`): the zone is kept as it was at
submission, and each result is written only into the field groups that have not changed since
(`build::editedGroups`: root and tune; loop; start, end and fades; level; key and velocity ranges).
This compares values where `../dsp/analysis/NOTES.md`, *Results into a zone edit*, keeps an edit
counter per group: every edit is a whole-instrument value here, so a value comparison sees each edit
without every edit path keeping counters (an edit undone back to the same value counts as no edit,
which is the same outcome). A note tells the user how many zones were left as they set them.

**Not here yet:** the editor's own direct edits (a knob on a zone) go through `setInstrumentData`
and are not undo steps until M4 gives the editor one `juce::UndoManager` for every edit, which the
builder then takes instead of its own; *Analyse* on load is never automatic (instrument formats carry
their roots).

## Tests

`AgateTests "[build]"` (every call above with the real analysis on the committed corpus, the
processor's Record path and undo), `"[zones]"` (the zone jobs, the edit-meanwhile rule, Crop to new
file), `"[build][flex]"` (Render Flex and Live Flex), `"[m2]"` (the M2 demo through the processor and
`deliverPending`: a folder dropped on Optimized and played; a Quick Slice replayed at 120 BPM from its
Drag MIDI pattern with Flex); `"[import]"` (every format through the processor, the presets kit,
the browser and a drop; a pack by entry; a missing sample marked, then relink and its undo; SFZ's
starting CCs); `AgateTests_build` (the area alone, no analysis code).
