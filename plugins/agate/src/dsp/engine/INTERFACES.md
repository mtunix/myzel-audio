# Interfaces: how Agate's areas meet

The contract headers M1's areas build against. The NOTES stay the authority on behaviour (this
folder's `NOTES.md` on instrument data, Settled 13); this page says which header carries what,
who implements it, and on which thread each call runs. The public part of a contract header changes
only by agreement, reported with the change; private members and helpers are the owner's.

| Header | Carries | Implemented by | Threads |
|---|---|---|---|
| `player/PlayRegion.h` | `Pos` (32.32), `Tier`, `LoopMode`, `LoopSpec`, `PlayRegion` | header-only | any |
| `player/Player.h` | `SamplePlayer` (one per voice), `PlayerFactory` (kernels of a host rate), `makePlayerFactory()` | player | factory: message; player: audio |
| `stream/SampleData.h` | `SampleData`, `Region` (P = 400, planes E and O), `StreamRing` (layout and atomics), `SampleView`, `FrameRun` | header-only (the read protocol) | audio reads, loader writes |
| `stream/Stream.h` | `StreamPort` (rings and their memory, start, restart, stop, offline wait), `SampleStore`, `planResidency()` | stream | as marked per call |
| `stream/VoiceSource.h` | `VoiceSource` (one per pool voice: its player and ring, the run-out restart, the underrun margin `framesNeeded` and the offline wait behind one verdict per tick) | header-only (stream) | audio; built on message |
| `flex/Flex.h` | `flex::Config`, `Start`, `Supply`, `Want`, `Voice` (one stretcher slot: its FIFO view, start, refill, loop, release, end, file position), `Pool` (slots per config), `Factory`, `makeFactory()`, `overflowSlots` | flex | factory and pool: message; slot: audio |
| `stream/Store.h` | `Store` (the `SampleStore`), `sharedStore()` (one per process while an instance lives) | stream | message |
| `engine/Modulation.h` | sources, targets with ids, units, limits, rates; `InstrumentSources`, `NoteSources`, `TargetSums` | header-only | any |
| `engine/Instrument.h` | `Instrument`, `Group`, `Zone`, `Rules`, `MatrixSlot`, settings, `Globals`, `Handle` | header-only; the instrument area adds message-thread helpers in `Instrument*.cpp` | message |
| `engine/voice/Voice.h` | `VoiceProcessor`, `InstrumentModulation` (mono LFOs), `VoiceFactory` (matrix compile, note-on evaluation), `VoiceControl`, `VoiceStart` | voice DSP | factory: message; voice: audio |
| `engine/Events.h` | `Event`, `Expression`, `HostParameters`, `Transport`, `BlockContext`, `OutputBuses`, `NoteEnd` | header-only | audio |
| `engine/EngineSnapshot.h` | `EngineSnapshot`, its zones and groups, `ResolvedSample` | layout: engine control | built and deleted on message, read on audio |
| `engine/Telemetry.h` | `EngineTelemetry`: per pool voice its zone and playhead, counts, underruns, memory, the latched key switch | header-only | audio writes, any reads |
| `engine/Engine.h` | `Engine` (pimpl), `EngineParts`, `makeEngineParts()` | engine control; `makeEngineParts()` at integration in `src/dsp/EngineParts.cpp` | as marked |
| `formats/AgateDocument.h` | `readDocument`, `writeDocument`, `LoadReport` | instrument area | message or background |
| `plugin/InstrumentHost.h` | `InstrumentHost`: instrument data → located, loaded samples → snapshot → engine; the editor's load, edit and save calls | integration (`src/plugin`) | message, its worker thread |
| `plugin/Parameters.h` | `MacroParameter` (CLAP mono and per-note modulation), `MacroModulationSink` | integration | audio (modulation), message |
| `analysis/AnalysisJobs.h` | `JobRequest`, `JobResult` and its kinds, `Stages`, `Service` (the worker pool), `Client` (one per instance), `FieldGroup` | analysis | service: any; client: message; stages: worker |
| `build/Operation.h` | `Operation` (progress, cancel, one `InstrumentEdit`), `EditTarget`, `AnalysisPort`, `Mailbox`, `Context` | build | message; file work on the context's io thread |
| `plugin/InstrumentBuilder.h` | the operations the editor calls, each one undo step (`../../plugin/OPERATIONS.md`) | integration (`src/plugin`) | message |

**Dependency injection.** The engine reaches the player, the voice DSP and the streams only through
`EngineParts` (`PlayerFactory`, `VoiceFactory`, `StreamPort`, and from M2 `flex::Factory`, null for none), virtual calls once per segment or tick,
never per sample. Engine tests run on doubles (`tests/support/NullParts.h`); the processor gets the
real areas from `makeEngineParts()`. Per-sample code stays inside each area's own translation units.

**Build isolation.** `AgateTests_<area>` compiles `tests/<area>/*.cpp` and that area's own `.cpp`
files only (`tests/CMakeLists.txt`): player `src/dsp/player`, stream `src/dsp/stream`, voice
`src/dsp/engine/voice`, engine `src/dsp/engine` without `voice/` and `Instrument*.cpp`, formats
`src/formats` plus `src/dsp/engine/Instrument*.cpp`; `interfaces` compiles each header alone.
Headers are shared, so a contract header must compile after every edit. `AgateDsp` (the plugin,
`AgateTests`) compiles everything and is the integrator's.

## The calls, in order

- **Snapshot** (message): resolve samples (`planResidency`, `SampleStore::request`), then
  `Engine::buildSnapshot` (it calls `VoiceFactory::compileMatrix` and, when a sample streams,
  `StreamPort::makeRingPool`, and when a zone plays Flex `flex::Factory::makePool`, handed the last
  snapshot's pool to reuse), stamps its `keySwitchEpoch` (the host's, new for each load and each
  edit of the key-switch keys: `NOTES.md`, *The latch across loads*), then `Engine::publish`. The
  audio thread swaps at a block start; retired snapshots go back through the engine's release queue
  to `collectGarbage()`, which deletes them after `StreamPort::syncWithLoader()`. The ring pool
  (`polyphony + 32 + stream::spareRings` rings) is shared by the snapshots while the cap and the
  ring length stay (`../stream/NOTES.md`, *Rings*). The message thread runs this, or, while the host renders offline, the render thread
  inside `InstrumentHost::settle()`, one caller at a time under the host's lock
  (`../../plugin/NOTES.md`, *Offline render*).
- **Each tick** (audio, absolute 16-sample grid): the engine writes `InstrumentSources`, calls
  `InstrumentModulation::tick`, then per voice `VoiceProcessor::tick` (matrix Σm for every target),
  computes pitch and gains, `VoiceSource::beginTick (ratio)` (the player publishes the ring's rate),
  `VoiceProcessor::setGains`, `setLoop` when the loop moved, and `VoiceSource::ahead`: a fade when
  the frames ahead no longer cover the margin.
- **Render** (audio, segments inside one tick, split at events): `SamplePlayer::render` into the
  voice's scratch, then `VoiceProcessor::render` into its bus, `replace` for the bus's first voice
  in the segment (a −0.0 or denormal sample survives, Gate 1), else add. Buses no voice wrote are
  cleared; Volume and CC 7/11 apply after the voices.
- **Note-on** at sample t: `VoiceFactory::evaluateNoteOn` per candidate group (Sample select and
  start), zone selection, then per voice `VoiceSource::open` (`StreamPort::startStream` if the
  sample streams; it takes back a stopped ring no job is writing when none is free), `VoiceSource::start`,
  `VoiceProcessor::start`, `tick`, `setGains`, all at t (off the grid).
- **Release, end:** `release()` on both (the source restarts the ring for play to end on a looped
  streaming zone); `fadeOut` for kills, chokes and underruns; at the end `VoiceSource::stop`, and a `NoteEnd` when it was
  the note's last voice and its gate has closed (a note that started nothing ends at its note-off).

## Choices this contract makes

Where the NOTES were open (each listed as provisional in the M1 report): the engine owns the
snapshot release queue; the player publishes the ring's consumption rate and moves its trailing
edge; the voice's `VoiceSource` decides underrun fades from `framesAhead()` and the engine applies them; `SampleView` is header-only; zones
nest in their group (no `groupId` field); `Trigger` folds the note-context rule (`first`,
`legato`) as the `.agate` spelling does; loop points are whole frames (importers round); a group
carries `crossfadeSource` and `releaseVelocity`, which `../../formats/NOTES.md` does not spell yet.

## Joined in M1 (the integration, 2026-12-03)

`makeEngineParts()` (`src/dsp/EngineParts.cpp`) hands the engine the real player
(`player::makePlayerFactory`), voice DSP (`voice::makeVoiceFactory`) and stream
(`stream::makeStreamPort`); no contract header changed its public part. What the integration adds
on top (`../../plugin/NOTES.md`, *Built in M1*, for the processor side):

- **Data → snapshot** (`plugin/InstrumentHost`): a session document, an `.agate` file or an edit
  (a whole `Instrument`, so an undo step is a value) is read and its samples located on a worker
  thread (`formats::locateSamples`, then each found file's header through the stream's
  `makeFileReaderSource()`, which fills `SampleRef::info` so `planResidency` plans heads instead of
  whole files); a file that does not decode counts as missing and its zones are marked. On the
  message thread: `planResidency`, `SampleStore::request` per found sample, `Engine::buildSnapshot`
  and `publish` under the processor's engine lock (shared with `prepareToPlay`), and again from
  each `onReady` until every sample is ready or failed. A newer post supersedes an older one: a
  job whose revision is no longer the newest never sounds. An edit whose samples were all located
  before applies at once, on the calling thread.
- **The store is process-wide** (`stream::sharedStore()`), held by every instance's host, so two
  instances share loaded files and the loader's threads stop with the last instance.
- **`collectGarbage()`** runs on the host's 25 ms timer, after `deliver()` and any rebuild.
- **Offline**: the processor passes `isNonRealtime()` as `BlockContext::offline`; a streaming voice
  waits for its data (measured: the demo's offline render streaming equals resident memory to the
  bit, `[demo][stream]`).

## Joined in M2 (the integration, 2026-12-18)

The M2 areas meet the M1 engine through the headers above; `../../plugin/OPERATIONS.md` lists every
call the editor makes, with its threads, cancel and undo.

- **Flex** is a fourth part: `makeEngineParts()` sets `parts.flex = flex::makeFactory()`, so the
  processor plays Flex zones (Bungee links into `AgateDsp`, hence into every format); `NullParts`
  leaves it null and Flex zones play as plain ones. The host tempo reaches Follow tempo through
  `BlockContext::transport` (the processor reads the play head once per block); without one a Flex
  zone plays at its own tempo.
- **Analysis** runs behind one `Service` per process (`build::sharedAnalysisService()`: the pitch
  side's and the time side's stages, `clamp (cores − 2, 1, 4)` workers, the shared memory-over-disk
  cache for the option-independent kinds); each `InstrumentBuilder` holds a `Client` through `build::ClientPort`.
- **Operations** (`src/dsp/build`) read and commit whole instruments through `EditTarget`; in the
  plugin that is the processor, read with `InstrumentHost::latestInstrument()` (the newest posted
  edit while its new samples are located) and committed with `setInstrumentData`, one undo step each.
- **Record** captures the Record bus at the top of `processBlock`, before the engine writes Main
  (which may share its channels), into a `RecordBuffer` armed on the message thread.
- No contract header of M1 changed its public part except as each area reported: `EngineParts::flex`,
  `VoiceEvent::Reason::flexLimit`, `buildEngineSnapshot`'s Flex parameters, `VoiceSource`'s Flex
  calls, and `engine::flexZoneTempo` (`SnapshotBuild.h`, the Follow-tempo rule Render Flex shares).
