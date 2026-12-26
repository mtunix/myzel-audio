# Stream: sample memory, loading and disk streaming

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

How Agate gets sample frames to the player without the audio thread ever waiting (`PLAN.md`,
*Streaming*, *Interpolation*, *Gates* 1, 6, 7, 12): what the player sees, the load path and its
conversions, the resident regions, the per-voice rings and the loader pool, the queues, underruns,
memory, the fault-injecting reader for Gate 6, and RealtimeSanitizer on this toolchain. The engine
above is `../engine/NOTES.md`, the player that reads the frames `../player/NOTES.md`, the file
formats and the fingerprint `../../formats/NOTES.md`. Product names appear only here and in
`PLAN.md`.

Status: **M1 part a built, 2026-12-03** (`AgateTests_stream`, 38 test cases; Gate 6's rows measured,
*Gates*); M1 part b shares the ring pool across snapshots (*Rings*). The M0 specification below is
kept where it held and corrected where the build changed it, each change marked *(M1)* or *(M1b)*. Markers as in `../engine/NOTES.md`: **source**, **measured** (here: a
command run in this session, with its output), **Agate's design**, **inference**, **not verified**.

Files: `SampleData.h` (the layout and the read protocol, header-only), `Stream.h` (the area's entry
points), `Loader.*` (pool, rings, load tasks), `StreamPort.cpp` (the audio side), `Store.*` (the
sample store), `Residency.cpp` (`planResidency`), `PlaneDecoder.*` and `HalfBand.*` (frames to
planes), `FrameReader.*` (reading files), `FaultReader.*` (Gate 6's reader), `Realtime.h`
(`AGATE_NONBLOCKING`).

## Sources

| Source | What it gives | Read |
|---|---|---|
| sfizz `src/sfizz/FilePool.h`, `FilePool.cpp`, `Config.h`, `Voice.cpp` (`fillWithData`) at commit `f5c6e29`, BSD-2 | preload of `maxOffset + preloadSize` frames per file (default 8192), then a background load of the **whole file** into a per-file buffer whose `availableFrames` grows while voices read it; a global thread pool of `hardware_concurrency − 2` threads; loader threads raised to `SCHED_RR` at 50 % of the priority range (silently failing without the right); a 256-entry lock-free queue of load requests; files garbage-collected 5 s after their last reader; `loadInRam` loads every file whole; a voice reads at most the available frames (an unloaded tail ends it) | read |
| Shortcircuit XT `src/scxt-core/` at commit `9a98426`, MIT | generator and voice block structure (16-sample blocks) | read for the engine (`../engine/NOTES.md`); its sample streaming **not read** |
| `common/dsp/Interpolators.h` (`MirroredRing`), `common/dsp/Oversampler2x.h` (`LinearPhaseHalfBand`: `upsample()` writes the input to one phase unchanged) | the ring layout and the 2× converter | read |
| `libclang-rt-20-dev` 1:20.1.2-0ubuntu1~24.04.3 (Ubuntu 24.04 universe), downloaded with `apt-get download`, not installed | ships `lib/clang/20/lib/linux/libclang_rt.rtsan-x86_64.a` and `include/sanitizer/rtsan_interface.h` (`__rtsan_disable`, `__rtsan_enable`, `__rtsan::ScopedDisabler`) | read: the package listing and the header |
| LLVM, *RealtimeSanitizer* documentation | the `[[clang::nonblocking]]` attribute as the realtime marker, the intercepted calls | record only (not opened in this run) |
| Basalt's `tests/AllocationTests.cpp` | counting `operator new` on the audio thread | read |

## What the player sees

The interface between this folder and the player (**Agate's design**, fixed with
`../player/NOTES.md`, *The 2× source* and *Padding and the read window*):

```cpp
class SampleData                        // immutable once ready; shared, freed off the audio thread
{
    double fileRate;                    // the file's own rate
    int    channels;                    // 1 or 2 (a mono region's channel 1 points at channel 0)
    int64  frames;                      // file frames
    std::array<Region, 8> regions;      // resident runs of frames, each padded by P
    int    numRegions;
    bool   wholeFile;                   // one region covers [0, frames): nothing streams
    uint64 fileId;                      // equal for every version of one file
    int64  residentBytes;               // both planes and the padding
    std::atomic<bool> ready;            // set (release) after every region is written
    std::shared_ptr<void> storage;      // the planes and the file's loader entry (SampleStorage)
};

struct Region { int64 first, count; std::array<const float*, 2> even, odd; };
// even[c][i - first] is file frame i (plane E, the file itself, bit-exact);
// odd[c][i - first] is the 2x source's sample at i + 1/2 (plane O);
// both valid for i in [first - P, first + count + P), P = 400
```

*(M1)* The view is `SampleView` (`SampleData.h`): `find (f)` a run holding frame f (a region first,
padding included, else the ring), `findWindow (first, end)` a run holding a whole window (a region
may end inside a window the ring holds whole), `availableFrom (f, direction)` the readable frames
from f with regions and ring chained, `keep (first, end)` the voice's trailing edge and position,
`streamFailed()`. A `FrameRun` gives pointers by file frame into both planes.

- **Frames are file frames** everywhere: positions, regions, rings, loop points. The 2× source is
  **always built** (every tier reads it; a tier change never reloads) and stored as two planes, so
  every read is a contiguous run of one plane and the copy path reads plane E only.
- **Padding:** each region carries **P = 400** real neighbouring frames on each side, both planes
  (zeros beyond the file), so a kernel centred anywhere in `[first, first + count)` reads valid
  frames: the longest kernel reaches `4·N + 8 = 392` frames at the stretch cap (96 taps,
  `../player/NOTES.md`). P does not depend on the host rate, so a sample loaded before the host rate
  is known never reloads.
- **Reads go through a per-voice view** that answers one question: for a file frame f, pointers
  into both planes and an end e such that frames f… e are contiguous in memory, from a region or
  from the voice's ring; or "not available". With the ring's mirrored guard (below) **every
  available window of up to 2P + 1 = 801 frames is contiguous**. The player renders until its
  window leaves the run, then asks again.
- **The player never reads outside what the view gives.** A modulated loop point or start that
  would need frames that are not resident is clamped to what is (`../engine/NOTES.md`, *Edits during
  playback*).

## Load

### The path

All decoding runs on the loader threads (*Loader pool*), never on the audio or the message thread
(**Agate's design**):

1. **Open** with JUCE's `AudioFormatManager` (WAV, AIFF, FLAC, Ogg Vorbis: `PLAN.md`, *Decisions*),
   a plain stream reader. Never `MemoryMappedAudioFormatReader` (`PLAN.md`: a page fault on the
   audio thread is a blocking read). *(M1)* The loader reads through `FrameReader` (one open file,
   one thread at a time: `read()` returns the frames read, which may be fewer, or −1 on failure),
   opened by a `ReaderSource`: `makeFileReaderSource()` for real files (a manager per open, so workers
   open concurrently; *(M3)* a sample inside a container is read where it sits: a stored zip entry
   in place, a SoundFont's sample from the bank through `formats::openSoundFontSample`, so every
   reader site gets both), `FaultReaderSource` for the tests. `readFrames()` reads again after a short
   read, and frames outside the file read as zeros without touching the reader.
2. **Decode to float32**, deinterleaved, through the reader's `read()` into float. Integer PCM keeps
   its values exactly where float can hold them (16 and 24 bits: **measured**, every decoded sample
   times 2^(bits−1) is an integer, WAV, AIFF and FLAC); Gate 1's reference is the same reader's float
   output, so identity holds either way. *(#115)* A float file can hold NaN, infinity and values near
   the float limit; one NaN stays in a filter or stretcher for the rest of the note, and a run of
   3·10³⁸ overflows to the same in the interpolation (**measured**, `[badsamples]`). `readFrames()`
   sets every sample that is not within ±10¹⁵ (`cleanSamples`, `CleanSamples.h`) to 0 on the loader
   thread, and leaves every other one's bits as they are, so regions, rings, the zip and SoundFont
   readers and the editor's peaks get the same clean frames. The analysis, Render Flex and a
   recorded take read or write without `readFrames()` and call it themselves. Rejected: cleaning per
   voice (a cost on the audio thread, and once per consumer).
   A length is the header's word too. JUCE refuses a chunk longer than the rest of the file (the WAV
   then has 0 frames), but not a length named elsewhere: an RF64's `ds64`, an AIFF's `COMM` whose
   sound chunk was refused, a FLAC's `STREAMINFO`. A 4 kB RF64 that claims 10⁹ frames ran a whole-file
   load and Render Flex out of memory (at 6 GB of address space) and kept Quick's waveform reading silence (**measured**,
   `[claimed]`). `boundLength` (`HeldLength.h`, header-only) bounds the reader's length where Agate's
   areas open one: PCM by the file's bytes over a frame's, a codec by 8 192 frames a byte, more than
   FLAC (65 535 in at least 10 bytes) or Vorbis (4 096 in one) can pack. So a length the file can hold
   never changes, and a wrong one costs at most a header's worth of silence in PCM, 8 192 frames per
   byte in a codec.
3. **Channels:** mono stays mono (half the memory), stereo stays stereo; a file with more channels
   keeps its first two and says so in the load report.
4. **No rate conversion.** The player plays the file at any host rate through its ratio
   (`PLAN.md`, *Interpolation*: pitch and rate in one pass).
5. **2× source**, always: `myzel::dsp::LinearPhaseHalfBand<47>` (`common/dsp/Oversampler2x.h`,
   `../player/NOTES.md`, *The 2× source*), run over the region, its delay removed. Its `upsample()`
   copies each input sample unchanged to one phase (**source**): that phase is plane E, the file's
   samples to the bit (Gate 1 at every tier); the filtered phase is plane O. Streamed chunks run the
   same filter, primed with the 48 file frames before the chunk and run 48 past it, so they
   reproduce the region's plane O exactly (an FIR has finite memory; same arithmetic, same
   order). *(M1)* `HalfBand.cpp` takes the filter's taps but sums each output on its own, folded
   (`O[i] = Σ g_k·(E[i − k] + E[i + 1 + k])`, k = 0…47, in double, k ascending), so an output never
   depends on where a chunk starts: streamed plane O equals resident plane O to the bit in both
   directions (**measured**, `[view]`). Against `upsample()`'s own ring-buffer sum plane O differs
   by at most 2.98·10⁻⁸ (**measured**: half a float ulp, the rounding of the double sum), plane E
   not at all. `PlaneDecoder` makes both planes for regions and ring chunks alike, carrying the 96
   frames a run shares with the next so each frame is read once per stream. *(M2)* `computeOdd`
   widens a chunk's inputs to double once rather than once per tap: the loader's CPU fell by 60 %,
   plane O unchanged (*The loader's CPU figure*).
6. **Pad, prefault, publish:** regions are allocated once at their final size, written completely
   (which also faults every page in), and `ready` is stored with release. The message thread then
   rebuilds the engine snapshot with the new `SampleData`.

A sample that is not ready plays nothing: its zones are silent and marked, and a note-on finds
`ready == false` and starts no voice (**Agate's design**; `PLAN.md`, *Formats*: never refuse to
load).

*(M1)* Planes are allocated once at their final size and written completely before `ready`; a load
runs in steps of 65 536 frames so ring jobs, which the dispatcher serves first, are never stuck
behind a long file. A version nobody but its load task holds any more (an edit replaced it) stops
loading at its next step.

### Resident regions

Per file, the union over every zone that uses it, computed on the message thread from the zones and
the matrix (**Agate's design**; `PLAN.md`: the head covers the loop start and every reachable
start). H is the preload length (default 32 768 file frames, a user setting in *Advanced*, never
the document's), X a zone's loop crossfade, L its loop length; every region also carries P = 400
frames of padding each side; everything clamped to the file.

| Zone | Resident |
|---|---|
| forward | head `[start, start + reach + H)`; reach = `a · min (end − start, 20 s)`, a the largest `max (|amount|, |amountAtViaMin|)` over the non-bypassed slots that target *Sample start* and can reach the zone (scope all, or the zone's group), clamped to 1; 0 without such a slot |
| reverse | tail `[end − reach − H, end)` |
| looping (not one-shot) | `[ls − X, le)`; widened to `[ls − L − X, le + L)` when *Loop position* is modulated, to `[ls − X, ls + 2L)` when *Loop length* is, and to `[ls − L − X, le + 2L)` when both are (`../engine/NOTES.md`, *Targets*: position ±1 loop length, length ×0.5…×2 about `loopStart`) |
| looping with *play to end on release* | the loop region extended to `le + H`, the head of the stream that follows the release |
| a Flex zone (`../flex/NOTES.md`) | each region above extended by half of Bungee's largest input chunk on both sides (1 024 file frames for Rhythmic, 4 096 for Tonal at 48 kHz; twice that at 96 kHz) |
| any, in *Load into RAM* or when the file is no longer than `H + C` | the whole file |
| any whose length is unknown (no `info` in its `SampleRef`) | the whole file *(M1)* |
| a Render Flex file (`flex.renderedSampleId` of a zone with Flex on; *M2 review*) | the rows above for the zone as it plays from the file: start 0, loop and crossfade scaled by the stretched length over the zone's (`../flex/NOTES.md`, *Render Flex*), no Flex widening; the whole file when the original's length is unknown. The original stays planned too: it plays live Flex if the file is missing |

Regions closer than one chunk C are merged; at most 8 per file (more merge into the nearest). A
zone's loop is always resident: the player wraps inside memory, loop modulation never waits on the
disk, and only the run-up to the loop (and the run-out after a release) streams. A loop region over
30 s per channel is loaded anyway and named in the load report (a whole-file loop on a long file
costs its size).

*(M1)* As built (`Residency.cpp`, `planResidency`): every range is clamped to the zone's
`[start, end)` before the loader pads and clamps it to the file; reach, the loop widenings and the
Flex half-chunk use the file's rate from `info` (the half-chunk follows the ring's length:
1 024 or 4 096 at 44.1 and 48 kHz, ×2 at 96, ×4 at 192, ½ at 22.05, ¼ at 8, never below the 4 hops
Bungee reads, 2^⌊log₂ rate⌋ / 32 for Rhythmic; it was 0 up to 27.3 kHz until 2026-12-26). *Play to end* extends the widest
modulated loop end by H (`le + H` unmodulated); in a reverse zone it extends the loop's start
downwards by H, where its run-out goes. The plan carries `wholeFileUpTo = H + C` so the loader
applies the short-file rule when it learns the length. *Load into RAM* sums the stored size of every
sample with a known length (`(frames + 2P) · channels · 2 planes · 4 B`); unknown ones are whole
anyway. The caller fills `SampleRef::info` from the file's header before planning (the formats
relink reads it to compare lengths), so the unknown case stays the exception.

When an edit needs frames that are not resident (a new start, a new loop, a slot that now targets
*Sample start*), the store loads a **new** `SampleData` version with the new union; the next
snapshot takes it, and voices on the old version keep it until they end (`../engine/NOTES.md`,
*Snapshots*). A `SampleData` is never modified after `ready`.

### The sample store

- **One store per process**, shared by every Agate instance in the host (**Agate's design**: two
  instances on the same library share its memory; JUCE runs every instance's message-thread code on
  the one message thread). Keyed by the file's identity (path, fingerprint: `../../formats/NOTES.md`)
  each key holds its newest version and the users' region requests.
- **Lifetime:** snapshots own their `SampleData` through `std::shared_ptr`, destroyed on the message
  thread (*Release queue*) or, offline, by the render thread settling the instrument
  (`../../plugin/NOTES.md`, *Offline render*). The loader holds its own reference while it writes.
- **Load into RAM** (`PLAN.md`): a user setting (`UserSettings`, never the session), on by default,
  with a limit, default 1 GiB per instrument (both planes). An instrument whose total stored size
  is under the limit loads whole files; over it, it streams and the status line says so. The same
  path: whole-file regions, no rings.
- *(M1)* **As built** (`Store`): `request (source, plan, onReady)` returns the newest live version
  that holds the plan (a ready one by its regions, a loading one by what it was asked for), else
  a new one that loads in the background. A version holds a plan when every planned range lies in
  one of its regions; a whole-file plan needs a whole-file version. `onReady` runs on the message
  thread when that version is ready or has failed (`deliver()`, posted with
  `MessageManager::callAsync` by the process-wide store, `sharedStore()`; tests and tools call it
  themselves);
  completions are matched by a serial number, never by address. A failed version is never handed
  out again: the next request loads anew. `fileId` is kept per key for the process, so an edit that
  reloads a file keeps the voice's "same file" test (`../engine/NOTES.md`, *Edits during playback*).
  Two instances whose plans differ hold two versions (the overlap twice); a union of plans is not
  built, so that an old version's regions do not accumulate. *(M1b review)* The store takes a lock
  around its entries, so an offline render may request and deliver from its own thread; callbacks
  run outside it, on the thread that delivers. After each delivery it erases versions nobody holds
  and entries left with none, and each `SampleData` is its own allocation (`make_shared` kept the
  frames alive as long as a weak reference). The per-instance sample cache keeps only the samples
  the current instrument names.
- *(M1 integration)* **One store per process, while an instance lives:** `sharedStore()` returns a
  `std::shared_ptr<Store>` held by each processor's `InstrumentHost`, from a weak reference: the
  store and `sharedLoader()`'s threads are created with the first instance and stop with the last
  (pluginval opens and closes instances repeatedly; a static store would keep its threads until the
  library unloads). Rejected: a function-local static store (threads outlive every instance and
  stop during static destruction, after JUCE's message manager is gone).

## Streaming

### Rings

**Agate's design** on `PLAN.md`'s per-voice SPSC ring:

- **A ring pool, not a ring per voice:** a voice takes a ring at its note-on only if its sample
  streams. The pool holds `polyphony + 32 + 4` rings when any sample of the instrument streams and
  none when nothing does (a Quick instance with one short sound allocates nothing here). *(M1b)* **The
  pool outlives the snapshot:** the port hands the pool it made last to the next snapshot while a
  snapshot still holds it and its ring count and ring length fit, so an edit allocates no rings;
  a new cap or a faster file (a longer ring) builds a new pool on the message thread, voices keep
  their ring in the old one, and the old pool is freed with the last snapshot that holds it. The
  port keeps only a weak reference, so when nothing streams any more the rings are freed.
  **Measured** (`[ring]`, `AgateTests` *edits during streaming playback*): at cap 64 a pool is
  96 rings × 2 channels × 2 planes × (32 768 + 1 024) floats = 51 904 512 B (49.5 MiB; 100 rings
  with the spares since the review, 51.6 MiB); with a voice
  streaming, the heap grew by 52 007 120 B per edit when every build made its own pool (the M1a
  code, measured with the reuse switched off) and by at most 6.2 KiB per edit with it (twenty edits,
  the snapshot's own tables). Rejected: a pool per snapshot (49.5 MiB allocated and zeroed per
  edit, and two pools alive while the old voices drain); a pool owned by the engine for its whole
  life (the rings would stay allocated after the instrument stopped streaming).
- **Layout:** per channel and plane (E and O) `F + G` floats, F a power of two, G = 1 024 the
  mirrored guard (`MirroredRing`'s pattern: the loader writes slot s also at F + s when s < G), so
  any available window of up to 801 frames (the player's `2P + 1`) is contiguous.
- **Size:** F = the smallest power of two ≥ 0.6 s of file frames at the highest file rate among the
  instrument's streaming samples: 32 768 for files up to 48 kHz, 65 536 at 88.2 and 96 kHz. *(#110)*
  At most 524 288, a 768 kHz file's: the rate is a header's word, and at 100 MHz the rule made rings
  of 67 million frames. A file above it streams with less time in its ring.
- **Addressing:** file frame f lives in slot `f mod F` of both planes. The ring holds the valid run `[lo, hi)`
  as two `std::atomic<int64>`: the loader moves the leading edge (hi going forward, lo going in
  reverse) after writing, with release; the audio thread moves the trailing edge as it consumes,
  keeping the kernel's half-length behind the read position, with release. Each edge has one writer,
  so the ring is single-producer, single-consumer in either direction. Free space is
  `F − (hi − lo)`.
- **Start:** the stream starts P frames inside the end of the resident head (forward: at
  `headEnd − P`; reverse: at `tailStart + P`), so a window that crosses from the head into the ring
  finds a whole run in the ring. The view switches when the window lies entirely in the ring.
- **Stop:** a forward stream ends where the next resident region (the loop) begins plus P, or at the
  zone's end. A *play to end* release restarts the voice's ring from `le + H − P`.
- **States** (`std::atomic<uint8>` per ring): *free* → *active* (audio thread, at the note-on, after
  writing the stream's parameters: `SampleData`, first frame, direction, generation) → *stopping*
  (audio thread, at the voice's end) → *free* (loader, when it has acknowledged the stop and will not
  write again). Only the audio thread takes a free ring, so no two voices can claim one.
- *(M1b review)* **Reclaim:** a voice cut by a forced cut or a pool-wide kill stops its ring, and
  the dispatcher frees it only at its next round (up to 1 ms on): a chord of cap + 32 streaming
  voices replaced within one block found no free ring, and the new voices underran at once. Now,
  when no ring is free, the audio thread takes back a *stopping* ring no job is writing
  (compare-exchange *stopping* → *free*, the dispatcher doing the same); a stopping ring's old
  generation is never active again, so a job still deciding on it abandons. At most
  `maxLoaderWorkers` = 4 rings are being written at once, so the pool's 4 spare rings
  (`spareRings`) guarantee a ring for every voice of the pool. **Measured** (Gate 6, *a streaming
  chord of 64 replaced at one sample*): 0 underruns, 32 forced cuts. Rejected: waking the
  dispatcher from the audio thread (a system call), and a ring per voice slot (the 4 spare rings
  cost 2 MiB at cap 64).
- *(M1)* **The stream's fields** (sample, first and stop frames, direction, both edges) are written
  by the audio thread inside a sequence count: `generation` odd while it writes, +2 per start or
  restart. The dispatcher reads them between two equal even counts, so it never sees a half-written
  stream. A job publishes its edge by compare-exchange against where it began, so a chunk still in
  flight for an old stream is dropped (unless the new stream starts exactly where it does, and then
  holds the same frames), and it checks the state and generation before writing. A failed read
  marks the generation failed (`failedGeneration`): the stream gets nothing more and the voice fades
  on what it has; a restart begins a healthy generation.
- *(M1)* **Lifetime:** the loader reads a ring's `SampleData` only while preparing a new generation,
  when the ring is active, inside a dispatch round under the loader's lock; from then on its slot
  holds the file's `FileEntry` itself, and each job holds its own reference, releasing its slot
  last. *(M1b)* A snapshot is retired only once no voice refers to it, and a voice stops its ring
  before it lets go, so every ring a retired snapshot's voices took is *stopping* or *free* (or
  taken again by a voice of a live snapshot) when the message thread receives it; a round that
  began before a stop may still read the old `SampleData`, a round that begins after it cannot.
  `StreamPort::syncWithLoader()` takes the loader's lock once, so the round in progress ends, and
  the engine frees retired snapshots after it (`collectGarbage`, and the engine's destructor).
  A pool is destroyed with the last snapshot that holds it; its destructor unregisters it, and a
  slot a job is still writing goes to the loader, which frees it at a round once the job is done
  (*(M1b review)*: the message thread no longer spins on it). Rejected: waiting until every ring of the pool is free (`allRingsFree`, the
  M1a rule), which a pool shared with the playing snapshot never reaches, so retired snapshots and
  their samples would pile up while anything streams.
- *(M1)* **The voice's position:** `keep()` publishes the frame the voice reads (`readFrame`) beside
  its trailing edge; the dispatcher measures the time to empty from it, head included (a voice still
  on its head has an empty ring but frames ahead).
- **No free ring** (cannot happen with the spare rings and reclaim, kept for safety): the voice
  plays its resident frames and fades at their end as an underrun, counted.

### Loader pool

**Agate's design**, process-wide like sfizz's pool:

- **Threads:** one dispatcher and `clamp (hardware_concurrency / 4, 2, 4)` workers (`PLAN.md`: 2–4;
  the loader clamps any request to 1…4, the spare rings' bound). Shutdown waits up to 10 s for a
  worker in a read (`stopThread (10000)`): a stalled file can hold the host's unload that long.
  Priority `juce::Thread::Priority::high`, never a realtime class (it would compete with the audio
  thread; sfizz's `SCHED_RR` request needs privileges most desktops do not grant). What JUCE 9 maps
  `high` to on Linux is not verified.
- **The dispatcher** wakes every 1 ms (a timed wait, no signal from the audio thread), drains the
  request queue, and orders the active rings of every instance by time to empty:
  `(frames available ahead of the read position) / (consumption rate)`, the rate published by the
  audio thread per ring once per tick (a relaxed `std::atomic<float>`, file frames per second). A
  ring with free space ≥ C becomes a job, the most urgent first.
- **Jobs:** read C = F/4 file frames (8 192 at F = 32 768) from the ring's reader, convert (float,
  plane O primed with the 48 frames before), write both planes, publish the edge. Before each write the worker checks the ring's state and generation;
  a stopped ring is dropped mid-job. *(M1)* A job reads up to two chunks when the ring has room for
  them (one read and one delay for 16 384 frames), and the last run of a stream (its padding past
  the file's end) only once the ring holds it whole. Ring jobs go first, ordered by time to empty
  (a ring with no published rate yet counts as empty), then load steps.
- **One worker per file at a time:** a stalled or slow file blocks one worker, never the pool, and
  reads of one file stay sequential (kinder to a spinning disk).
- **Readers:** a cache per file of up to 8 open readers, kept 10 s after last use, opened and
  positioned by the workers; a ring's first job takes a reader and seeks to its first frame, later
  jobs read on. FLAC and Ogg Vorbis seek sample-accurately through JUCE's readers (inference on
  `ov_pcm_seek` and FLAC's seek table; M1's `[stream]` tests check it on each format).

Throughput is not the limit: 64 stereo voices at 48 kHz and ratio 1 read 12.3 MB/s of 16-bit or
18.4 MB/s of 24-bit PCM (arithmetic). Latency is: the time from a note-on to the ring's first data
must stay under what the head lasts, and the time between refills under what half a ring lasts.

| File frames | Ratio 0.5 | 1 | 2 | 4 | 8 |
|---|---|---|---|---|---|
| head, H = 32 768 at 48 kHz (whole) | 1.37 s | 0.68 s | 0.34 s | 0.17 s | 0.085 s |
| half ring, F = 32 768 at 48 kHz (or 65 536 at 96 kHz) | 0.68 s | 0.34 s | 0.17 s | 0.085 s | 0.043 s |

(arithmetic; the 2× source adds plane O beside each frame, so it doubles memory, not frames: the
times stay.)
sfizz's default head is 8 192 frames, a quarter of this (**source**, `Config.h`); 32 k frames keep a
spinning disk's seeks (about 10 ms each, inference) for 64 simultaneous note-ons inside the head at
ratio 1 with two workers.

### Request queue

*(M1: replaced.)* The M0 design was an SPSC queue, audio thread → dispatcher, of {ring, generation,
operation}. As built there is **no request queue**: the ring itself is the request. A start or
restart writes the stream under the generation count and sets the state; a stop sets the state. The
dispatcher, waking every 1 ms, scans every ring of every registered pool (at most a few hundred
atomics) and acts on what changed. Nothing can fill, so the full-queue fallbacks are gone; a start
needs only a free ring (none free: the voice plays its resident frames and fades, counted), and
thousands of starts, restarts and stops between two dispatcher rounds never block or allocate
(**measured**, `[queues]`). No semaphore, no system call: the dispatcher polls.

### Release queue

SPSC, audio thread → message thread, 64 entries of {kind, pointer}: retired engine snapshots (with
their ring pools and `SampleData` references) (**Agate's design**). The message thread drains it on a
50 ms `juce::Timer` and once more in the destructor after the audio has stopped. *(M1b)* What it
drains is freed after one `syncWithLoader()` (*Rings*, *Lifetime*); the M1a rule, a retired
snapshot waiting in a message-thread list until every ring of its pool was *free*, is gone with the
shared pool. If the queue is full, the audio thread keeps up to 16 retired items in a fixed local
array and retries next block; past that it leaves the next snapshot pending (`../engine/NOTES.md`,
*Snapshots*). *(M1)* The engine owns this queue (`Engine.cpp`, M1's interface decision); the stream
area gives it `syncWithLoader` and the lifetime rule under *Rings*.

## Underrun

**Agate's design** on `PLAN.md` (2 ms fade, a counter, the audio thread never waits):

- **Detected ahead.** At each tick a streaming voice compares the frames available ahead of its read
  position with what the next tick plus a whole fade can consume:
  `need = ceil (1.25·c·(16 + fadeSamples)) + reach`, c the file frames per output sample now and
  reach the kernel's reach at that ratio (at most 392 frames). If less is available, the voice
  starts its fade now, on frames it still has.
- **The fade:** 2 ms raised cosine (−74.5 dB on the click gate's measure, `../engine/NOTES.md`,
  *Click-free events*), then the voice ends and its ring stops. A voice underruns at most once.
- **If data still run out inside the fade** (the pitch rose faster than the margin's 25 %), the
  player reads zeros for the missing frames and the voice ends; counted as a hard underrun, which
  Gate 6 requires to stay 0.
- **Counters:** per instance, `std::atomic<uint32>` underruns and hard underruns, read by the status
  line (`PLAN.md`, *UI*) and `AgateMeasure`; reset when the user clicks them.
- *(M1)* A voice's `VoiceSource` (`VoiceSource.h`, header-only) owns its player and ring: it
  takes and stops the ring, restarts it for a play-to-end run-out, applies the margin
  (`framesNeeded`) on the player's `framesAhead()` and the offline wait, and answers once per tick
  whether there is enough ahead; the engine fades on its verdict and owns the counters
  (`Telemetry.h`). The stream area's tests drive the same `VoiceSource` over a checking player that
  reads as the player does (`tests/stream/StreamHarness.h`, `CheckingPlayer`, `TestVoice`), and its
  own cases (`VoiceSourceTests.cpp`, `[source]`) cover the run-out restart, the verdict and the end.
- **Offline render** (`isNonRealtime()`, `../../plugin/NOTES.md` (g)): a voice whose data are not
  there **waits** instead of fading: the block waits for the loader (a timed wait in steps of 1 ms,
  no limit), because the host is not waiting on a sound card. This is the one place the audio
  callback may block, and only while the host renders offline; real-time playback never waits.
  *(M1)* `waitForData` waits for the frames asked plus the kernel's P beyond them (at most half a
  ring), returns at once when the stream has delivered all it will, and returns false when the
  stream failed or the voice has no ring, so a failing file fades instead of hanging the render
  (**measured**, `[underrun]`).

## Flex voices

A Flex voice (`../flex/NOTES.md`, M2) reads plane E only, through the same view, on the zone's
unrolled timeline, and feeds Bungee; its player then reads the stretcher's output FIFO, never the
ring. What changes here (**Agate's design**):

- **Consumption rate** published per tick is `|s| · fileRate` file frames per second (s the Flex
  speed), not the pitch ratio, so the dispatcher orders its ring by the speed the stretcher reads.
- **Trailing edge:** Bungee's input chunk reaches up to half its width behind and ahead of the
  grain position (1 024 file frames for Rhythmic, 4 096 for Tonal at 48 kHz; measured chunk sizes in
  `../flex/NOTES.md`, *Cost*). A Flex voice keeps its ring's trailing edge at the oldest frame the
  next grain can need, so a Flex ring holds at most 8 192 frames behind its read point at 48 kHz,
  inside F = 32 768.
- **Head extension:** the resident regions of a Flex zone are extended by that half-chunk
  (*Resident regions*), so the note-on's pre-roll reads only resident frames.
- **Ahead:** the underrun margin above uses the chunk's forward reach instead of the kernel's.

**As built in M2** (2026-12-18, `VoiceSource.h`): `openFlex` opens the ring as `open` does and keeps
the voice's stretcher slot; `start` starts the slot on the zone and the player on the slot's FIFO;
each `beginTick` runs the player's, then refills the slot past the player's new read point.
`keep` is the Flex reader's (the oldest and newest file frame each grain read), so the trailing
edge follows the grains, and the ring's `rate` is `|s| · fileRate` every tick. A grain whose frames
are not in the view yet is not computed: offline the source waits on the stream (`waitForData`,
up to 8 times a tick) and retries, in real time the voice fades as an underrun (`ahead` answers
`fade` once). The release with play to end restarts the ring for the run-out as a plain voice's
does; a Flex voice's slot goes back to its pool at `stop`.

## The audio thread never waits

The rules for everything on the audio side of this folder (and the engine's `process()`):

1. No lock, no allocation or free, no file or console I/O, no system call (no semaphore post, no
   futex wake, no sleep), no exception.
2. Every byte it reads was allocated and written by another thread before being published with
   release, so its pages are resident. Memory is not locked (`mlock`): under memory pressure the
   kernel could still swap it out; locking is left for a later measurement (*Proposed changes*).
3. It talks to other threads only through the two SPSC queues, the ring edges and states, and
   relaxed or release/acquire atomics; every atomic it uses is lock-free
   (`static_assert (std::atomic<int64_t>::is_always_lock_free)`).
4. When something is not there it degrades and counts: a sample not ready plays nothing, an empty
   ring fades, no free ring plays the head, a full queue retries next block, a full release path
   defers a swap.

## Memory

Arithmetic on the layouts above, float32, both planes (**measured** as arithmetic, M0 integration):

| Item | Size |
|---|---|
| One ring, stereo, F = 32 768 (files up to 48 kHz) | 540 672 B (528 KiB) |
| One ring, stereo, F = 65 536 (88.2, 96 kHz files) | 1 064 960 B (1 040 KiB) |
| Ring pool, cap 64 (100 rings) | 51.6 MiB; 101.6 MiB at F = 65 536 |
| Ring pool, cap 128 (164 rings) | 84.6 MiB; 166.6 MiB |
| Ring pool, cap 256 (292 rings) | 150.6 MiB; 296.6 MiB |
| One stereo head, H = 32 768 file frames, with its padding | 537 088 B (524.5 KiB) |
| 1 000 stereo samples' heads | 512 MiB |
| One minute of stereo 48 kHz, whole (*Load into RAM*) | 44 MiB (a 16-bit WAV of it is 11 MiB on disk) |

Every figure is twice what a 1× store would take: the price of the 2× source, which the player's
study chose for every tier (`../player/NOTES.md`, *The 2× source*). Rings exist only while
something streams. The header's read-out (`23 / 64 · 412 MB`, `PLAN.md`, *UI*) sums regions, rings
and Flex slots. The engine's figure for the rings is the port's
(`StreamPort::memoryBytes`, the pool's own allocation), so it holds for the 8 192-frame floor of slow
files too (#59: the engine's own arithmetic had started at 1 frame and reported 4 096-frame rings
below 6.8 kHz).

## The fault-injecting reader (Gate 6)

**Agate's design**: the store opens files through a `ReaderSource` interface; tests and
`AgateMeasure` give it one that serves in-memory files through a `FaultInjectingReader`, compiled
into `AgateDsp` and used only by them. *(M1)* It is a `FrameReader`, not a
`juce::AudioFormatReader` (a JUCE reader cannot return fewer frames than asked), over JUCE's reader
for the file's format, so in-memory WAV, AIFF, FLAC and Ogg all work; `encodeAudio()` makes them.
Faults live in a `FaultFile` shared by every reader of one file and change at any time (atomics).

| Fault | Parameter | Behaviour |
|---|---|---|
| delay | `delayMs` per `read()` call | sleeps before returning the data |
| jitter | `jitterMs`, seeded | adds a uniform delay in [0, jitterMs) (`juce::Random` from the file's seed); Gate 6's 2 ± 2 ms is `jitterMs = 4` |
| stall | `stallFrom`, `stallMs` (0: until `release()`) | the first read reaching the frame starts it; every read reaching it blocks until it ends; it happens once |
| hold | `hold()`, `release()` | every read blocks until released (the tests' stall at a chosen time) |
| short read | `shortFraction` | returns that fraction of the frames asked, at least one; `readFrames()` reads again |
| fail | `failFrom` | a read reaching the frame returns −1; the ring's generation is marked failed (the voice fades as an underrun) |
| instant | — | no delay: the reader Gate 7 uses |

A synchronous loader mode (requests serviced inside the test's call, no threads) lets unit tests
step the protocol deterministically.

## RealtimeSanitizer

Checked in this session (measured: the commands' output):

- `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0`, the dev build's compiler, rejects the flag:
  `g++: error: unrecognized argument to '-fsanitize=' option: 'realtime'`.
- No Clang is installed (`clang`, `clang++`, `clang-18…22` not found; `/usr/lib/llvm-18` holds no
  `bin`).
- The distribution offers `clang-20` 1:20.1.2-0ubuntu1~24.04.3 (`apt-cache policy`); its
  `libclang-rt-20-dev` package contains the RTSan runtime and `rtsan_interface.h` (listed and read
  from the downloaded `.deb`, not installed). That header has only `__rtsan_disable`,
  `__rtsan_enable` and `ScopedDisabler`; the realtime context is the `[[clang::nonblocking]]`
  attribute (LLVM documentation, not opened in this run: not verified here).

So RTSan is available on this machine only after `sudo apt install clang-20` (the user's decision,
not taken). *(M1)* `Realtime.h` defines `AGATE_NONBLOCKING` and the port's audio-side calls carry
it; the `AGATE_RTSAN` option is not added yet (nothing here can build or check it). ThreadSanitizer
(GCC 13.3) ran instead over the threaded tests (*Gates*). The plan (**Agate's design**): an Agate CMake option `AGATE_RTSAN` (off by default,
Clang ≥ 20 required, an error otherwise) adds `-fsanitize=realtime` to `AgateTests_stream`,
`AgateTests_engine` and `AgateMeasure`; a macro `AGATE_NONBLOCKING` expands to
`[[clang::nonblocking]]` under `__has_feature (realtime_sanitizer)` and to nothing elsewhere, on the
engine's `process()` and the stream's audio-side functions. Without it, the allocation counter
(Basalt's `AllocationTests.cpp` pattern) and a test-only lock and syscall audit by code review
stand in. Whether GitHub's Ubuntu 24.04 runners carry Clang 20 is not verified.

## Gates

| Gate | Stream check |
|---|---|
| 1 Identity (stream share) | the identity render with the file streaming (H = 4 096 so most of it streams) equals the resident render to the bit; plane E equals the file's samples to the bit, resident and streamed |
| 6 Streaming, nominal | 64 voices for 60 s at 48 kHz: 4 s notes on random keys ±12 st (ratios 0.5…2), 16-bit stereo files of 20 s, H = 32 768, two workers, the fault reader at 2 ms ± 2 ms per read: **0 underruns, 0 hard underruns**. Reported: 128 and 256 voices, H = 8 192, one worker, ratio up to 4 |
| 6 Streaming, stalled | the same, one file stalled for 3 s while 16 voices stream it: each of those voices underruns exactly once (counter = 16), each fade's click crest ≤ −60 dB, voices on other files 0 underruns, 0 hard underruns; after the stall, new notes on that file stream normally |
| 6 Streaming, failing | a file that fails mid-stream: its voices fade and count, the instrument keeps playing |
| 6 Real time | the nominal run under RTSan (`AGATE_RTSAN`) with no report, where Clang ≥ 20 is present; the allocation counter always |
| 7 Determinism (stream share) | streaming with the instant reader renders identically to resident at block sizes 1, 7, 64, 512; zero underruns |
| 12 Perf (stream share) | 64 voices streaming real files from the SSD, `.cache/agate/perf/` (generated, not committed): zero underruns over 60 s; worst time to empty reported; the loader's CPU reported |

### Measured in M1 (2026-12-03)

`AgateTests_stream`, Release, on this machine (24 hardware threads, shared with other sessions).
The rows run on a real-time paced audio thread (256-sample blocks at 48 kHz) with voices that read
as the player does and fade on the engine's margin (`tests/stream/StreamHarness.h`, `TestVoice`, on
the real `VoiceSource` since #59):
16-bit stereo 20 s files, eight of them, notes of 4 s on random keys, every frame a voice passes
compared with the file (plane E exactly, one plane-O value per tick). Loader CPU is the process's
CPU time minus the audio thread's; "busy" is the workers' time in jobs, the reader's sleeps
included.

| Row | Underruns | Hard | Wrong frames | Worst time to empty | Loader CPU (busy) |
|---|---|---|---|---|---|
| 64 voices, 60 s, H 32 768, 2 workers, ±12 st (`[.slow]`) | 0 of 960 notes | 0 | 0 of 412 934 816 | 0.247 s | 31 % (103 %) |
| 64 voices, 8 s, the same (default run) | 0 | 0 | 0 | 0.250 s | 24 % (80 %) |
| 64 voices, 20 s, 1 worker | 0 | 0 | 0 | 0.246 s | 27 % (90 %) |
| 64 voices, 20 s, H 8 192 | 0 | 0 | 0 | 0.076 s | 32 % (108 %) |
| 64 voices, 20 s, ±24 st (ratio up to 4) | 0 | 0 | 0 | 0.122 s | 36 % (122 %) |
| 128 voices, 20 s | 0 of 640 | 0 | 0 | 0.248 s | 53 % (179 %) |
| 256 voices, 20 s, 2 workers | 1 578 of 2 187 | 0 | 0 | 0 s | 78 % (189 %) |
| 256 voices, 20 s, 4 workers | 0 of 1 280 | 0 | 0 | 0.245 s | 113 % (360 %) |
| 128 voices, 20 s, H 8 192, 1 worker, ±24 st | 845 of 1 152 | 0 | 0 | 0 s | 35 % (89 %) |
| Stalled: file 0 held for 3 s under its 16 voices, 10 s | 16, one per voice | 0 | 0 | | |
| Failing: file 0 fails from frame 60 000, 16 voices on it, 6 s | one per completed note on it, none elsewhere | 0 | 0 | | |

- **Nominal (Gate 6): passes**, at 64 voices for 60 s with 0 underruns and 0 hard underruns, and
  the audio thread allocated nothing (the counter, `[realtime]` and every row above).
- **Stalled: passes** on the stream's share: each of the 16 voices on the stalled file underran
  exactly once, voices on the other seven files none, no hard underrun, and the 16 notes started
  on that file after the stall streamed with no underrun. The fade's click crest is the engine's
  and `AgateMeasure`'s (not measured here).
- **Failing: passes:** every completed note on the failing file faded once, the other files played on.
- **256 voices need more workers:** two workers spend their time sleeping in the reader's
  2 ± 2 ms per read (busy 189 %, CPU 78 %) and fall behind; four hold. `clamp (hardware / 4, 2, 4)`
  gives four from 16 hardware threads; a 4–8-thread machine gets two and is good for about 128
  voices at this disk latency (an SSD's read latency is far below 2 ms: not measured here).
- **ThreadSanitizer** (GCC 13.3, `-fsanitize=thread`, run with ASLR off for TSan's mapping check):
  no report over `[ring]`, `[queues]`, `[loader]`, `[fault]`, `[view]`, `[load]`, `[underrun]`,
  `[realtime]` and the nominal and stalled rows. Under TSan the paced rows underrun (decoding is
  several times slower instrumented); their thresholds are the Release build's.

### Gate 6 through the engine (M1b, 2026-12-03, `AgateMeasure stream`)

The real engine and voices (not `TestVoice`), the threaded loader with two workers, the
fault-injecting reader at 4 ms jitter per read, eight 16-bit stereo 20 s files, notes of 4 s
(0.15 s apart) on keys ±12 st, paced in real time in 256-sample blocks at 48 kHz, H 32 768.

| Row | Gated | Measured |
|---|---|---|
| 64 voices, 60 s | 0 underruns, 0 hard, 0 allocations | **pass:** 0 of 960 notes, 0, 0; loader 35 % of a core (busy 106 %), worst time to empty 0.244 s, worst block 0.77 ms late |
| stalled: file 0 held 3 s under 16 lanes | one count per voice sounding at the hold, up to one more per note started during it; the other files 0; hard 0; nothing later than 1 s after the hold; the isolated 220 Hz voice's fade ≤ −60 dB | **pass:** 30 in [16, 32], telemetry = kills (31, the isolated voice included), others 0, hard 0, later 0; the fade's crest −65.4 dB (96 samples) |
| failing: file 0 fails from frame 60 000 | its voices fade and count, the others 0, hard 0, Main (files 1–7) within ±3 dB from 4 s to the last second | **pass:** 28, 0, 0, −0.40 dB |
| 128 voices, 20 s | reported | 0 of 640; loader 57 % (busy 180 %) |
| 256 voices, 20 s, 4 workers | reported | 0 of 1 280; loader 111 % (busy 360 %); worst block 1.72 ms late |
| 64 voices, H 8 192 / 1 worker / ±24 st, 20 s | reported | 0 / 0 / 0 underruns; worst time to empty 0.076 / 0.193 / 0.116 s |
| Gate 12: 64 voices from disk, 60 s (`.cache/agate/perf`, the page cache dropped first) | 0 underruns, 0 hard | **pass:** 0, 0; loader 28 % of a core, worst time to empty 0.247 s |
| *(M1b review)* a streaming chord of 64 (cap 64) replaced by 64 new notes at one sample, offline | 0 underruns, 0 hard, 0 allocations | **pass:** 0, 0, 0; 32 forced cuts (before the reclaim: the new voices underran) |
| the same, paced | reported | 0 underruns, 32 forced cuts (`--quick`, load average 6) |

RealtimeSanitizer: not built (no Clang ≥ 20); the allocation counter stands in. A bug in the
measurement found on the way: the note script was built lane by lane, so a key's "held until" came
from a later note of another lane and, at 60 s, every key looked held (fixed: built in time order).

### The loader's CPU figure (M2, 2026-12-18, issue #7)

The M1 verify run read the loader at 67.9 % of a core (busy 138 %) on the nominal row and 62.3 % on
Gate 12's disk row, against 35 % and 28 % recorded in M1b. **Not a code regression:** built at the
M1 commit (`a84f1bb`) and at the M2 base, interleaved on the nominal row (20 s, load average 4–6),
the loader reads 30.3 / 30.2 % and 29.8 / 30.1 %, 33.8 % at 60 s, and its threads retire the same
work to within 1 %: 100.8 / 100.7 G user-space instructions over the gate's rows at M1, 100.7 /
100.7 G at the base (`perf_event_open` on each thread, both core types).

**The figure is CPU seconds, and they depend on where the loader runs.** The reference is hybrid
(P-cores 0–15, E-cores 16–23). The same build and the same instructions, the whole process pinned
(**measured**, load average 4, twice each):

| Cores | Loader CPU | Busy | Instructions per cycle | Clock |
|---|---|---|---|---|
| E-cores only (16–23) | 47.1 % | 112 % | 1.71 | 3.6 GHz |
| P-cores only (0–15) | 28.5 % | 93 % | 2.31 | 4.7 GHz |

Unpinned on a loaded machine the scheduler puts most of the loader on P-cores (about 20 % of its
cycles on E-cores, measured below), so it reads like the P-core row. The verify run was the only
one on a quiet machine (load average 1.96 at its start): a loader on the E-cores, at a lower clock
than under load, accounts for 68 % and the higher busy figure. **Likely, not confirmed** (no quiet
window since). Ruled out: the M1b ring reclaim, the dispatcher's 1 ms poll and the run length (all
the same at `a84f1bb`; 60 s reads as 20 s); the page cache (the nominal row reads from memory).

So the next run can tell, the loader CPU rows carry the work in units the placement does not
scale, and the placement itself: user-space instructions per second of every thread but the audio
one (the workers and the dispatcher, which JUCE leaves named after the process), instructions per
cycle, the mean clock, and the share of cycles on E-cores (`kit::OtherThreadCounters`, Linux, one
counter per core type; `GateStream.cpp`).

**Where the work is:** callgrind on the loader threads (nominal row): 94 % of their instructions
in `halfBand::computeOdd` (plane O), 2 % reading, the rest copies. `computeOdd` widened each input
float to double once per tap, 96 times per input; it now widens a chunk's inputs once (64 outputs
and their 95 frames of margin) into a stack array, the same doubles summed in the same order, so
plane O does not move a bit (`[load]`, Gates 1 and 7). Nominal row, 20 s, interleaved, unpinned:

| Build | Loader CPU | Busy | User-space instructions per second | Instructions per cycle |
|---|---|---|---|---|
| before (load average 3.7–7.4) | 33.1, 31.5, 30.0, 30.1, 30.5, 30.1, 29.7 % | 94–98 % | 2.75 G | 2.22–2.24 |
| after (load average 3.7–7.4) | 13.9, 12.9, 12.1, 12.3, 12.5, 12.0, 12.1 % | 76–79 % | 1.62 G | 4.28 |

Instructions fell by 41 % and each cycle retires about twice as many (the loads and
widenings the taps no longer do), so the CPU fell by 60 %.

Pinned after the change: E-cores 14.0 %, P-cores 11.3 % (busy 79 / 76 %). Busy is now mostly the
fault reader's 4 ms jitter sleeps. Gate 12's disk row (8 s, `--quick`): 26.6 % of a core before,
10.5 % after (busy 8 %, 28 % of the cycles on E-cores).

## M1 test plan

`AgateTests_stream` (this folder):

| Tag | Tests |
|---|---|
| `[load]` | decode of 16-bit, 24-bit, 32-bit float WAV, AIFF, FLAC, Ogg; mono, stereo, 4-channel (first two kept); padding values (P = 400, both planes); plane E exact, plane O equal to the half-band; streamed plane O equal to resident; regions merged and capped at 8 |
| `[regions]` | the resident table above for forward, reverse, loop, loop position, length and both modulated, play to end, sample-start reach scaled by the slots' amounts and scopes, Flex extensions, whole-file cases |
| `[ring]` | SPSC edges forward and reverse; mirrored guard contiguity for every window ≤ 801; wrap at every offset; generation and stop protocol (a stopped ring is never written again); a full pool |
| `[view]` | head → ring hand-over at every offset of the overlap; every read returns the file's frames to the bit (streamed vs resident) |
| `[loader]` | urgency order; one worker per file; reader cache reuse and expiry; seek accuracy per format |
| `[underrun]` | detection margin; fade starts before data run out; counter once per voice; hard underrun with a pitch jump beyond the margin; offline waits and renders identically to an instant reader |
| `[queues]` | request and release queues never block; full-queue fallbacks; snapshots and pools freed only on the message thread, only when their rings are free |
| `[fault]` | every fault mode of the reader; the synchronous loader |
| `[realtime]` | allocation counter over a streaming render; the RTSan build when enabled |

`AgateMeasure stream` runs Gate 6's rows (`--voices`, `--head`, `--workers`, `--stall-ms`,
`--quick`) and prints underruns, hard underruns, the worst time to empty and the loader's CPU.

*(M1)* Built: every tag above, plus `[gate6]` (nominal for 8 s, stalled, failing; the 60 s row under
`[.slow]`, the other sizes under `[.report]`, `-s` prints the figures) and `[stress]` (a consumer
racing three threaded workers with restarts and stops, every frame checked). Not here: the RTSan
build (no Clang ≥ 20). Gate 1's and Gate 7's stream shares through the engine and the processor,
the click crest of the underrun fade and `AgateMeasure stream` were built in M1 part b (*Gate 6
through the engine*, below). The paced rows depend on the machine keeping up in real time; on a loaded CI runner they can
underrun for reasons outside the code, and the row's lateness and worst block are printed with it.
They are tagged `[paced]` (with the fault reader's timing case and Gates 1 and 6 in `AgateTests`),
and ctest runs them alone (`RUN_SERIAL`, `tests/CMakeLists.txt`): on the three-core macOS runner,
beside the determinism gate under `ctest -j 4`, the nominal row underran 84 times with the audio
thread 35 ms late, and one jittered read took 62 ms. Run alone they still failed there (2026-12-04:
27 underruns in the nominal row, a 10 ms jittered sleep on the test's own thread took 65 ms, the
paced audio thread 38 ms late): the runner's VM stalls threads, whatever the code does. ctest labels
them `paced`; macOS CI runs them in a step of their own, up to three tries, that reports without
failing the job (`.github/workflows/ci.yml`). Linux and Windows CI gate on them.

## Proposed changes to PLAN.md

Applied in the M0 integration (2026-12-02), with item 1's figures replaced by the two-plane layout
(*Memory*).

1. ***Streaming*:** rings come from a pool of cap + 32 taken only by streaming voices (none when
   nothing streams), not one per voice; ring size F = 32 768 file frames up to 48 kHz (65 536 at
   88.2 and 96 kHz), with the memory table above.
2. ***Streaming*:** loops (and the run-out after *play to end*) are always resident, so only the
   run-up to the loop streams; the head covers the start, the sample-start reach (capped at 20 s)
   and, for reverse zones, the end.
3. ***Streaming*:** the loader pool is process-wide (one dispatcher, 2–4 workers), the sample store
   is process-wide and shared by instances; the dispatcher polls every 1 ms so the audio thread makes
   no system call; one worker per file at a time.
4. ***Streaming*:** "Load into RAM" is a user setting with a per-instrument limit (default 1 GiB of
   both planes).
5. ***Gates* 6:** the nominal and stalled rows above with their numbers; RealtimeSanitizer needs
   Clang ≥ 20, not installed here (GCC 13.3 has none); add `AGATE_RTSAN` and say that without it
   the allocation counter stands in.
6. ***Interpolation*:** the 2× source is made with the linear-phase half-band whose copied phase
   keeps the file's samples exactly, which is what lets Gate 1 hold at every tier.
7. ***Performance budget*:** add the stream's rows (loader CPU, worst time to empty) to Gate 12's
   report.
8. **Later, not v1:** `mlock` of rings and heads where `RLIMIT_MEMLOCK` allows, after measuring
   whether swapping ever reaches them.

Proposed in M1 (2026-12-03), for the integration:

9. ***Streaming*:** "Requests go through lock-free queues" becomes: the audio thread writes each
   ring's stream under a sequence count and the dispatcher, polling every 1 ms, scans the rings;
   no request queue (*Request queue*).
10. ***Gates* 6:** the measured rows (*Measured in M1*): 64 voices for 60 s with 0 underruns; the
    stall and failure rows pass; 256 voices need four workers at 2 ± 2 ms per read.
11. ***Streaming*:** the worker count stays `clamp (hardware / 4, 2, 4)`; say that a machine with
    two workers is good for about 128 streaming voices at 2 ms per read.

## Not verified

- What `juce::Thread::Priority::high` maps to on Linux in JUCE 9.
- *(M1: measured)* JUCE 9's 16- and 24-bit integer decoding is exact in float (WAV, AIFF, FLAC).
- *(M1: measured)* JUCE 9's WAV, AIFF, FLAC and Ogg Vorbis readers seek to the frame: 40 random
  reads of 4 096 frames each equal the sequential decode to the bit (`[loader]`).
- The LLVM RTSan documentation; RTSan on CI runners.
- Spinning-disk seek times (the 10 ms is a common figure, not measured here); nothing in this file
  ran against a disk.
