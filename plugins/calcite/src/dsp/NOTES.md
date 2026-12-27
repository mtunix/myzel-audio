# Calcite: the handover, the loudness match and the switch

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

How Tap's audio reaches Switch and how Switch plays it (PLAN.md, *The handover*, *Loudness
match*, Agreed 15–17). Code: `link/` (segment, slots, rings), `loudness/` (the meter),
`switching/` (Switch's signal path). Every `.cpp` here is compiled into both plugins.

## The segment

Tap and Switch are separate binaries (`.vst3`, `.clap`, `.lv2` each, loaded `RTLD_LOCAL`), so a
C++ static in one is invisible to the other even in one process (*Host study*, PLAN.md). They meet
in one named OS shared-memory segment per user, mapped by `common/link/SharedMemory` (shared with Spinel; the
slots and their rules are Calcite's own, `link/Segment`):

- **Name:** `/myzel-calcite-<layout>-<uid>` (`shm_open`, Linux and macOS; macOS allows 31
  characters), `Local\MyzelCalcite-<layout>` (`CreateFileMapping`, Windows: per login session).
  `<layout>` is `layoutVersion` in `link/Layout.h`: a build with another layout maps another
  segment, so two layouts never read each other.
- **Life:** mapped on first use (a function-local static: Tap's and Switch's constructors map it on
  the message thread, the audio threads only read the pointer), once per binary, never unmapped. On POSIX it outlives the
  processes (in `/dev/shm` until reboot), which is harmless: zero-filled memory is its empty state,
  and every slot's state says whether it is in use. Windows drops it with the last process.
- **Size:** 16 slots × (2¹⁸ frames × (8-byte tag + 2 floats)) ≈ 64 MB of address space. On Linux
  the slots' headers are reserved (`posix_fallocate`) when the segment is mapped, and a slot's 4 MB
  when a Tap claims it: a full `/dev/shm` (Docker's default is 64 MB) then leaves that Tap unlinked
  instead of faulting (SIGBUS) on an audio thread. Windows commits the whole mapping against the
  page file; macOS's shared memory is not sparse.
- **Tests** map a private segment per process (`tests/PrivateSegment.cpp`) and remove it at exit:
  ctest runs test cases as parallel processes.
- **Refused** (`shm_open` fails, the magic word is wrong): Tap only silences (its lamp says
  unavailable), Switch shows *Unavailable* and passes the mix.

## Slots

A Tap claims a slot when it is built: the first free one, or one whose owner is gone, active or
half-claimed (a host that crashed). The state and the owner's process ID share one 64-bit word
(`claim`), so the compare-and-swap compares both: two Taps reclaiming the same dead slot cannot both
win. **Owner gone** means its process ID runs no process (`kill(pid, 0)`, `OpenProcess`), or runs
one that started at another time than the slot recorded (`/proc/<pid>/stat` field 22,
`proc_pidinfo`, `GetProcessTimes`; unknown times count as alive): the POSIX segment outlives
processes, so a process ID is reused sooner or later. Hosts in separate PID namespaces sharing
`/dev/shm` (a Flatpak sandbox) are not told apart. Claiming bumps the slot's **epoch** and clears
its link ID before anything is written; leaving clears the link ID, bumps the epoch and frees the
slot. A 17th Tap gets no slot: it outputs silence and its lamp says unavailable.

- **Link ID** (16 hex digits, `link/LinkId.h`, never all zeros) is published in the slot; Switch
  finds its Tap by it at every block. A second live Tap with the same ID (a track duplicated with
  its Tap, a session opened twice) takes a fresh ID on registration, so the first keeps the pairing.
- **Name** is written under a seqlock (`nameSeq`: set odd from whatever it was, then the next even
  number, so a write cut short heals at the next one) and read by Switch's message thread, which
  gives up after 64 busy tries and shows no name rather than hang.
- **Rate:** the Tap's `prepareToPlay` rate. A Switch at another rate plays silence and shows
  *Rate mismatch*. `prepareToPlay` also bumps the epoch: what was written before is stale.
- **Liveness for the status:** `lastWriteNs` (the Tap's last block) and `lastReadNs` (any Switch's
  last read, for the Tap's lamp), steady clock, the same across processes on one machine.

## The ring

Each slot holds a ring of 2¹⁸ frames (5.5 s at 48 kHz, 1.4 s at 192 kHz; REAPER renders up to
0.62 s ahead), indexed by position modulo its length. Every frame carries a 64-bit **tag**: 16 bits
of epoch (never 0, so a zeroed tag matches nothing), one bit for the clock (timeline or stream),
25 bits of write generation, and bits 18 to 39 of the position: its low 18 bits are the frame's
index in the ring, so the tag tells 2⁴⁰ samples apart (66 days at 192 kHz).

- **Per-frame seqlock.** The writer stores 0 in the tag, a release fence, the two samples
  (`std::atomic_ref`, relaxed), then the tag with release. The reader loads the tag (acquire), the
  samples, an acquire fence, the tag again, and takes the frame only if both loads are equal and,
  the generation aside, the tag it wants. A torn or overwritten frame reads as silence.
- **The generation** counts Tap's blocks (mod 2²⁵). Without it a frame rewritten at the same
  position (a loop shorter than the host's render-ahead, a host replaying a block) got its old tag
  back, and a read across the rewrite took the left sample of one write and the right of the next:
  the threaded test found 1 in 20 000 frames torn that way (*M3*). A read would now have to stall
  across 2²⁵ of Tap's blocks to be fooled: 12 hours at 64-sample blocks and 48 kHz, about half a
  minute for the threaded test's unpaced Tap. With 7 bits (layout 3) that test's Switch, preempted
  mid-frame on a loaded machine, was fooled (*Generation widened*).
- **Changing hands mid-block:** after reading, Switch looks at the slot again (acquire fence;
  state, link ID, epoch). If the Tap left or the slot was claimed while it read, the block is
  silence: a new owner clears the link ID before it writes a frame.
- **One writer, any readers.** Reading changes nothing in the slot but `lastReadNs`, so two
  Switches reading one Tap each get the whole reference (the Pairing gate's "decided in M1").
- **A mono Tap** writes its channel to both sides; a mono Switch plays `0.5 (L + R)`, which for a
  mono Tap is the channel exactly.
- **Bypassed:** Tap writes nothing (and outputs silence; Switch says *No signal*).

### Reading by timeline position (playing)

While the host says the transport plays and gives `timeInSamples`, Tap writes each frame under
its position and Switch reads exactly the frames for its own positions. That is the whole
alignment: whatever the host renders ahead, splits, throws away at a seek or wraps at a loop, a
position's sample is the one Tap heard there. A frame the ring does not hold for that position
plays as silence. A loop shorter than the host's render-ahead would overwrite positions before they
are read (not met: REAPER's lead is ~0.2 s).

It needs Tap to have written a position before Switch reads it. On the master bus the host
guarantees that; on a plain track it does not (PLAN.md, *Placement*), and Any track reads `delay`
samples back instead.

### A host that runs a track ahead by its latency

REAPER compensates a track's latency by starting the track earlier, by the latency its plugins report, rounded up to whole blocks. So
the delay Any track reports makes Switch ask for positions that much later in the song, and the delay cancels itself: at blocks of 512 Switch
ran 1 536 samples ahead of its Tap instead of 512, and read 960 back. A longer delay changes nothing.

So the Tap reports the same latency (*Settled* 62), and both tracks run equally far ahead. `SwitchProcessor::refreshLink` asks every live Tap in its slots four
times a second while Placement is Any track (`SwitchEndpoint::requestDelay`); Tap's own timer looks as often (`TapProcessor::refreshLatency`).

- **`delayRequest`**, one word of the slot: the samples in the low 24 bits, the time of asking in ms above them. It lies in what was padding
  between the name and the tags, which every build of layout 4 leaves at 0: the layout is the same, an older Tap ignores it and an older Switch never asks.
- **It lapses** after eight looks (2 s) without a new request: Placement back on Master bus, the slot emptied, Switch gone. Counted in looks, not
  in time: both timers run on the message thread, and after a stall Tap may look before Switch has asked again.
- **Two Switches:** the longer delay counts while it is asked for (2 s).
- **What it does not cover:** plugins with latency after Switch on its track, or on a bus it feeds. They start Switch's track earlier still, which its Tap does not know
  (*inference*, not measured). Latency before Switch is no matter: the host gives Switch the position its audio has there.

### Tap late

A frame `readFrame` misses is **not reached yet** unless the ring holds a later timeline frame of this
epoch there (overwritten, which is Switch too far behind, not the Tap). An older position of this
epoch, a stream-order frame (after a stop the ring is full of them), another epoch's frame or an empty
tag all count. So a Tap its host gives no play position, beside a Switch that has one (two hosts, one
stopped), also reads as Tap late, where Any track would not help; rare enough to leave. A block with such a miss, from a Tap that wrote
within 250 ms (`lastWriteNs`; one silent longer is muted or gone: No signal), sets
`ReadResult::tapBehind`. The engine counts the samples of consecutive blocks that set it and publishes
`lastBehindNs` once they reach 0.25 s (or twice the Any track delay, if longer), so a
host's one-off reordering never reaches it. The status shows Tap late for a second after the
last one, ahead of Linked.

### Stopped: stream order

Stopped, or without a position from the host, both sides count their own samples (the stream
clock). Tap publishes its count (`freeHead`); each Switch keeps a cursor and reads forward from
it. Underrun: the frames it has, then silence, and the cursor waits at the head. A cursor that is
invalid (a new Tap, a new epoch, ahead of the head, or more than half the ring behind) starts again
one block behind the head. While stopped the reference track itself is silent; this keeps a live
input on the Tap's track audible.

## Loudness

`loudness/LoudnessMeter`: BS.1770 (ITU-R BS.1770-5) gated loudness.

- **K-weighting at any rate:** the shelf and the high-pass from their analogue prototypes by the
  bilinear transform, with the prototype parameters libebur128 fits to BS.1770's 48 kHz
  coefficients (shelf f0 1681.97 Hz, gain 4.00 dB, Q 0.7072; high-pass f0 38.14 Hz, Q 0.5003).
  At 48 kHz they give the published coefficients within 1e-9.
- **Blocks:** 400 ms every 100 ms (75 % overlap), the channels' mean squares summed (weight 1 for
  L and R), `L = −0.691 + 10 log10 z`.
- **Sliding window:** a block enters the window only if it is above the absolute gate (−70 LUFS);
  the window keeps the last 300 such blocks (30 s of signal, Agreed 12). A pause therefore holds the
  reading instead of draining it. The reading is the relative-gated (−10 LU) mean of the window,
  recomputed per hop on the audio thread (≤ 300 entries, two passes).
- **Bad samples:** NaN and infinity go into the filters as silence. Let in, one stays in a filter's state for
  good, and every block after it is NaN, which no gate stops (issue #87). So one costs its own sample of
  the measurement; a stream of nothing else is a pause. What is heard is not touched.
- **Conformance:** EBU Tech 3341 cases 1–5 within ±0.1 LU at 44.1, 48 and 96 kHz (window long
  enough for the whole case). Cases 6–8 need 5.1 or the EBU's programme files: not run.

## Switch

`switching/SwitchEngine`, per block (split at the prepared maximum). Sixteen reference slots (one per
Tap the segment holds, PLAN.md *Settled* 42), each with its endpoint, meter, match, Trim and fades;
the heard one is `Settings::reference` while Listen is on.

1. **Sources:** each slot's Tap (by link ID) is read into its own scratch pair, every block, whatever
   is heard; an empty slot reads nothing. A new Tap in a slot is taken at once while that slot is not
   heard; while it is, the old one fades out over 10 ms, then the new one fades in (a gap of at most one
   block).
2. **Meters:** the input (the mix after the mastering chain) and every filled slot's reference.
3. **Match, per slot:** `mix − reference`, clamped −24 … +6 dB. A reading while the slot is not heard is
   taken as it is, so a switch lands on a settled match (*Settled* 46); while heard, a one-pole per block
   with a 0.5 s time constant (98 % in 2 s), from 0 dB for the first one (a reference heard through a
   silent intro of the mix glides to its match: −67.7 dB on the click measure). Either side without a
   reading holds the gain: that is for a pause, of the mix or of the same Tap. A new Tap is another song: it
   resets its slot's meter **and** its match, so it plays at its own level until it is measured (issue #86,
   *Settled* 54); so does a Tap that went and came back. The match changes over in silence, the old Tap
   faded out. It is tracked whether Match is on or not, and `ReferenceReadouts::matchDb` publishes it either
   way: the editor shows the difference while Match is off (PLAN.md, Agreed 19). It is NaN, a dash in the editor, while there is none:
   nothing measured yet, a new Tap, an empty slot.
4. **Gain, per slot:** its Trim (raised-cosine ramp, 20 ms; snapped while not heard) × its match (Match
   on/off weighted over 20 ms on a raised cosine, one weight for all; the drift a straight line across each
   block) × its source fade.
5. **Crossfade:** 20 ms between any two of Mix and the slots. Each source has a level stepping 0 … 1 and a
   gain `sin (90° × smooth (level))`; since the raised cosine is symmetric, two levels that add to 1 give
   the equal-power `cos`/`sin` pair exactly, with no corner. A new choice waits until the running fade
   lands (`fadeTarget`, at most 20 ms), so every fade starts settled and no level turns round mid-ramp: one
   that did read −48.7 dB on the click gate (*Settled* 47). Settled on the mix the input is left untouched
   (bit-identical); settled on a slot the output is its reference times its gain, without a mix term (a
   NaN in the mix cannot leak in), so with Match off and Trim 0 it is that Tap's input bit for bit.
6. **Render safety:** `isNonRealtime()` snaps the crossfade to the mix and keeps it there (no fade
   into a render). Bypass fades to the mix like Listen.
7. **Placement** (PLAN.md, *Placement*): before all of this the input goes through a delay line, fed
   every block whatever the delay, and comes out `Settings::delay` samples late (0 on Master bus: the
   input is left untouched); the reference is read for the positions those samples had (*Jumps on Any
   track*). A new delay takes over in
   silence: the whole output dips over 10 ms on a raised cosine, the delay changes at 0, the output
   comes back. Bypass and render keep the delay, so the latency the host compensates is always true.

The clicks, measured (`ClickTests`, Basalt's 3rd-difference crest against the programme RMS,
48 kHz, low sines so the signal's own crest is −122 dB): Listen −101 … −109 dB, a slot's Tap changed
−95.4 dB, Match −107 dB, Trim −103 … −106 dB, Bypass −103 … −104 dB, Placement −96.0 … −101 dB (on
Mix and on Reference); between slots −103.3 … −109.7 dB, one change mid-fade −102.7 dB (`SlotTests`);
gate −60 dB. With Match on, a heard slot's Tap changed for one 12 dB louder −95.2 dB and back −97.1 dB,
the first match reading after it −85.6 and −102.4 dB (`SlotTests`); a sine looping on Any track −109.8 dB
(`PlacementTests`). A linear ramp
would read about −53 dB (its corners); the first version, whose gain ramp restarted every block
with the match drift, read −60.6 dB on Trim.

### Jumps on Any track

Beside the mix's delay line runs one of play positions (`positionLine`, written every block): for each of the
last `delay` samples the position the host gave it, or that it had none (stopped). What comes out of it is
what the mix's line plays at that moment, cut into runs of contiguous positions (`ReadRun`), one read each;
usually one a block, two where a jump falls inside. So nothing has to be known about the loop: the end of
the loop is simply the last position before the jump.

- **A wrap, a seek, a stop** look alike from here and are handled alike: the last 20 ms before the jump
  play out, then what follows it, for the mix and the reference (*Settled* 56). After a stop the last
  20 ms of the timeline, then stream order.
- **Playback starts** with what the Tap sent while stopped, in stream order (silence, on a track that is
  silent there), where `position − delay` read 20 ms from before the start.
- **Master bus** (delay 0) reads the block's own position in one read, as before.

`position − delay`, the first version, was silent for 20 ms after every wrap (issue #88).

### Loops as long as the ring

A loop slightly longer than the ring (2¹⁸ samples, or a multiple; 5.5 s at 48 kHz) has its start at the same places in
the ring as its last samples, and a Tap that runs ahead writes the start before Switch has read the end. So each endpoint
keeps a copy of its own of what the Tap has sent ahead (`SwitchEndpoint::Ahead`, issue #97, *Settled* 61), and plays from it
where the ring holds another frame.

- **One contiguous stretch**, from the end of the last block to the first frame the Tap has not written: 2ⁿ frames, at least
  0.65 s (REAPER renders up to 0.62 s ahead); 32 768 at 48 kHz, 256 kB a slot. A block copies at most twice its length and
  256 frames, so no block pays for a whole lead.
- **The ring comes first.** The copy is used only for a frame the ring no longer holds, and only while the play position
  runs on: a jump, another Tap or another epoch empties it, so an earlier pass is never played.
- **The segment is unchanged** (layout 4): a Tap of 0.2.0 works with it.
- **What is left:** a loop longer than the ring by less than the Tap sends at once. Then the start overwrites the end before any
  Switch block runs. With blocks of 512, loops up to 511 samples longer lose at most twice that at the wrap; with four blocks
  sent at once, loops up to 2 047 longer. From one such stretch on, nothing is lost. Before, it was the Tap's whole lead,
  up to a quarter of a second and more.

Measured before with a loop of 2¹⁸ + 1 024 samples and a Tap 10 240 ahead: 1 536 samples silent at each wrap on Master
bus, 1 056 on Any track. Now none, for leads of 0 to 29 760 samples on both (`PlacementTests`, `[loop]`).

## Which Taps fill a slot

`SwitchProcessor::refreshLink` (four times a second, and after a restore or a choice): a live Tap that holds no
slot and is not in `unplacedTaps` takes the first empty slot. `unplacedTaps` is state (*Settled* 57): a Tap
goes in when it leaves its slot by hand, or when it turns up while all sixteen are taken, and out when it gets a slot.

**A temporary link ID** (*Settled* 58): a Tap makes a random one in its constructor, and its session replaces it.
Where the timer runs in between, the random one takes a slot. Switch therefore remembers each Tap it has just
met, with its place in the segment, until it has sent a block (`lastWriteNs`, 0 after a claim). If its ID is
gone by then and a Tap is live at the same place, that is the same Tap under its real ID: the slot is
emptied and the ID forgotten. A Tap that is gone before it ever played, its place taken by another within
a tick (250 ms), counts as the same, which is harmless.

## Saving on any thread

A host may call `getStateInformation` on any thread, while the message thread writes the state tree (a slot's
Tap, Placement, a name). Both plugins save from `SessionSnapshot` (common/DESIGN.md), a copy published after
each change; Switch takes the parameters from their atomics, and writes one only where it differs from the copy's,
as the APVTS does, so the bytes are the ones the live tree gives at rest. The race is a string freed while it is
copied: a test has to write new strings, not copies of one it holds.

A host may restore on any thread too (common/DESIGN.md, *Restoring on any thread*; issue #101). The live tree follows on
the message thread; Tap's link ID and name and Switch's Placement and latency are taken from the restored state at once,
before the session is published.

## From the review (M1)

An independent review of `link/`, `switching/`, `loudness/` and the processors found eight things,
all fixed: the segment's mutex reachable from the audio thread; a slot changing hands mid-block;
the reclaim race; a name seqlock that could stay odd and hang a listing; process-ID reuse; the
first match reading jumping; `atomic_ref<const T>` (C++26) and a missing include; a full
`/dev/shm`. Switch's restore off the message thread no longer edits the state tree (its timer
pairs it). It checked and found sound: the frame seqlock (Boehm's fence form), the epoch wrap,
destroy/claim ordering, the stream FIFO, zero-fill and the magic, `steady_clock` across processes,
chunking, the identity and NaN paths, BS.1770 gating. Not covered by tests then: concurrency
across threads and processes (every test was one thread, one process). The seqlock's same-tag
rewrite was found only in M3, by the threaded test.

## Measured (M1, 2026-12-10)

- **Cost** (`CalciteTests "[.perf]"`, 48 kHz stereo, 512-sample blocks, load average 1.8): Tap
  0.005–0.008 % of a core, Switch 0.050 % on Mix, 0.079 % on Reference (budgets 0.05 % and 0.2 %).
- **REAPER 7.85, Linux** (portable copy, headless; the real plugins; a recorder plug-in after
  Switch on the master logging every output sample with its playhead position; reference a 32-bit
  float noise file; Listen Reference, Match off; play from 0, seek to 10 s, seek to 3 s):
  - anticipative FX on (default): **305 472 of 305 472** frames after the first 100 ms equal the
    file at their position, bit for bit; no silence after the seeks;
  - reference track armed and monitored (the real-time path): aligned at offset 0 exactly; the
    residual, 3.2e-4 RMS (≈ −70 dBFS), is the monitored live input mixed into the track, which Tap
    hears as part of it.

## M3 (2026-12-10)

- **Two threads** (`tests/ConcurrencyTests.cpp`, `[threads]`): Tap rewrites a 64-frame loop as fast
  as it can, each pass with other values (right is minus left), while Switch reads the same loop on
  its own thread for 1.5 s. Every frame read must be one pass's or silence. Before the generation
  bits: 748 to 3 710 of about 60 million frames torn per run; since: 0 in five runs, 2 to 6 % silent
  (frames read mid-write). Across processes it is the same memory and the same atomics; no test
  forks.
- **The match on music** (`tests/LoudnessTests.cpp`): two 5 s album masters from AlbumDB (CC BY 4.0,
  `tests/corpus`), each looped, at their 44.1 kHz: an open mix against a dense reference, the same
  mix 12 dB down, and a dense mix 10 dB down against the open one. After 30 s on Mix and 0.5 s on
  Reference, the reference's next 10 s read within 0.061 LU of the mix's (matches −7.4, −19.4,
  −2.6 dB; gate 0.5 LU).
- **REAPER 7.85, Linux**, again with the generation bits (layout 3), as *Measured*: anticipative FX,
  play, two seeks: **304 448 of 304 448** frames after the first 100 ms the file's at their position,
  bit for bit; armed and monitored: aligned, the residual the live input.

## Placement (2026-12-10, after M3)

- **REAPER on the user's machine** (a real audio device, 48 kHz; a diagnostic build logging every
  block, not kept): Tap and Switch on two plain tracks ran on the anticipative workers, Switch reading
  each position 0.12 ms before Tap wrote it, so nothing was found; on the master, Switch ran on one
  thread ≈ 197 ms after Tap. The study's headless runs had Switch on the master only.
- **Tests** (`tests/PlacementTests.cpp`, `[placement]`): Switch run before its Tap: Master bus plays
  nothing past the crossfade and says Tap late, also after a stop has filled the ring with stream-order
  frames; Any track plays the source 960 samples back bit for
  bit, and on Mix the input 960 samples back bit for bit, Linked; a Tap that stops is No signal; Any
  track after its Tap (on the master) plays the same; the latency 0, 960, 1 920 (96 kHz), 2 048 (blocks
  of 2 048), 882 (44.1 kHz), and the session keeps it. `[latency]`: both tracks run ahead by what their plugins report, in whole
  blocks of 64 to 2 048: gaps while the Tap reports nothing, none once it reports Switch's latency.
- **REAPER 7.86, Linux** (2026-12-27, VST3, a dummy sound card, 48 kHz): silent samples of the reference on Any track, four plain starts of 2 s each (512 without: twelve).

  | Blocks | Tap reports nothing | Tap reports 960 |
  |---|---|---|
  | 512 | 13 … 26 % | 0 while playing |
  | 480 | 9 … 12 % | not run |
  | 256 | 44 … 51 % | 0 while playing |
  | 512, 4 096 samples of latency before Switch | not run | 0 while playing |

  At a stop, the samples Switch's track had been given ahead of its Tap (64; 4 160 with the chain) stay silent.

## Generation widened (2026-12-13, #61)

- **The failure:** the threaded test failed once in a full parallel ctest run (3 wrong frames in
  50.8 million). Reproduced with 40 copies of it at once on 24 cores, 3 rounds: 1 run of 120 failed,
  one torn frame, left from Tap's pass 28 248 and right from pass 43 992, 123 × 128 passes apart.
  Switch was preempted between its two sample loads while the unpaced Tap wrote some 15 000 blocks
  (a few ms), and the 7-bit generation came back to the value Switch had read first.
- **The ordering was sound:** no frame came from another position, and every torn one is explained
  by the wrap.
- **The fix:** layout 4; the tag drops the position's low 18 bits (the ring index holds them) and
  the generation takes 25 bits. The same load, 10 rounds of 40: 400 of 400 runs pass. The test now
  counts torn and misplaced frames apart and prints the first few with their passes;
  `LinkTests` checks the tag's layout (generations 128 apart differ, positions round-trip).

## Reference slots (2026-12-15, #63)

- **Cost** (`CalciteTests "[.perf]"`, 48 kHz stereo, 512-sample blocks, one core, load average 3.9, so
  upper figures): one Tap 0.05 % on Mix, 0.11 % on Reference; three slots filled 0.11 % and 0.17 %;
  sixteen 0.46 % and 0.53 %. About 0.03 % a filled slot, nearly all of it the K-weighted meter.
- **Tests** (`tests/SlotTests.cpp`, `[slots]`): each of three slots plays its Tap bit for bit, and the
  sixteenth does; on Mix the input passes bit for bit with every slot read and trimmed; a switch between
  any two slots and one mid-fade stay under −102 dB; after 10 s on Ref 1 every slot's match equals its
  difference within 0.05 dB, and Ref 2's holds from its first heard block; a Trim acts on its slot only.
