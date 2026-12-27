# Blocks: one gain per ess

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

Engineers often fix esses by hand: cut the audio around each one, crossfade the cuts, pull the piece down.
For one unmoved recording that is a gain curve: a crossfade between a signal and `g` times the same signal is a
ramp from 1 to `g`. Blocks makes that curve inside the plugin. The song is played once (**Scan**), every ess
becomes a **block** with one steady gain, and the user corrects the few that are wrong.

## Behaviour

- **Auto | Blocks** is a session setting beside the latency mode, not a parameter: a preset, A/B or automation
  never changes it. Auto is Halite as it was, bit for bit.
- **A block's level** is the S it holds for Burst Guard's time in all, 20 ms by default (`levelOf`, one rule for found and drawn blocks; *The level*).
  **Its cut** = what Threshold and Range make of that level (`automaticCutDb`) less the user's trim, 0 to 24 dB; off: 0.
  So Threshold and Range still move every block at once, and at one Threshold both modes take about the same off an ess on average.
- **Every ess candidate is a block,** also under the threshold: its cut is 0 until Threshold or a trim gives it one.
- **In a scanned stretch only blocks cut the Ess band.** Everywhere else, while the transport stands still, and where the
  audio is not what was scanned, the live detector does. Harsh is always live.
- **Shape is kept per mode** (`blockShape`, a session setting, default Wide): Wide is the cut and the pull-down;
  Split and Spectral read the same cut.
- **Scan** listens while the transport plays, from the press to the stop or a second press, and adds to what is known:
  a section played again replaces that section only. A new scan keeps the user's trims, offs, edges and
  hand-drawn blocks where the audio is still the same.
- **Off, not gone:** deleting a block the scan found turns it off, or the next scan would bring it back. A
  hand-drawn block is deleted.
- **Changed settings** (`ScanConditions`): the blocks play on with the levels they have and the display asks
  for a new scan. The threshold used is that of the scan's Detection, the unit its levels are in.

## Where it acts

`BlockPlayer` rewrites the Ess reductions of each `DetectorFrame` before the chain stores them (`HaliteChain::Publisher::hop`).
Everything after that is unchanged: shapes, stereo modes, latency, the display feed, Harsh. Spectral has one addition:
a trim may ask for more than Range, and then a bin may lose as much (`SpectralSettings::pastEssRange`).

- **The curve** is a depth (1 − linear gain): each block's, risen and fallen by fades centred on its
  edges (*Options*; by default raised cosines of 10 ms), and summed. Two blocks sharing an edge so cross from one gain to the other; two closer than a fade meet
  half-way.
- **Its place.** `ReductionTrack::render` draws a quadratic B-spline whose weight for hop h is centred on sample 32 h + 47: 15
  samples after the hop's end, in Live 47 (`HaliteChain::renderDelay`). A hop therefore takes the curve's value there.
  The B-spline also flattens a curve by an eighth of its 2nd difference; the player puts that back, never past the
  curve's own values, so a plateau stays exact.
- *Measured* against the input cut, crossfaded and turned down by hand (Wide, cuts to 24 dB, 44.1 to 192 kHz, Normal and
  Live, look-ahead 0 to 10 ms): plateaus within 5·10⁻⁸ of the signal's peak, the input bit for bit between blocks, fades within
  9·10⁻⁴ at 44.1 and 48 kHz, 1.6·10⁻⁴ at 96, 4·10⁻⁵ at 192. One sample of misplacement would show as 3·10⁻³. The rest is the hop
  grid: a raised cosine's curvature jumps at its ends, where no smooth curve through 0.7 ms hops follows; the best one
  possible (least squares, computed) still misses by 6 to 7·10⁻⁴ of a full cut. Without the correction it was 3·10⁻³ (computed).
- **The live detector and blocks** mix in linear gain. A stretch's ends have raised cosines at their place in the song; stopping,
  Blocks on or off, and changed audio start one of the same length when they happen. Fully live, the frame is not touched.
- **Threshold and Range** move each sounding block's gain through two one-poles of 3 ms, onto the target exactly.
- **Starts, jumps, loops.** A start inside a block has its gain from the first sample: the chain makes the three hops the
  B-spline reads before the first one, and in Live moves the restart's boundary a hop back. A start between blocks does the same: Live
  would play its first hop with the cut of the place it left. The audio still in Normal's
  delay gets the hops the look-ahead had not brought yet (`Publisher::finish`). Played shorter than the latency
  between two jumps, the oldest audio loses its reductions, as in Live mode: `ReductionClock` holds two tracks.
- **The song's position.** The chain lets a host stray by 32 samples from block to block. With Blocks on, strays that add up
  to more than that restart the analysis at the host's position, or the blocks would drift off their esses. Open: a host
  whose position runs a little faster than its audio (a play rate of 1.01 to 1.06) so restarts it again and again, which starves Harsh and the
  live detector (removed: -11.4 dB under the input falls to -23.2 dB at 20 samples a block). Realigning the player alone would cure it.
- **Clicks** *measured* (330 Hz sines, 9 dB blocks, 3rd-difference crest, gate −60 dB): edges, plans, Blocks on and off,
  Threshold and Range in steps, stops, loops: −76 dB or less in Wide; the sines alone have −79 dB. Split and Spectral pass too.
- **Cost** *measured* with 2000 blocks in a 10-minute song, 48 kHz: 0.03 to 0.06 % of a core over Auto (load average over 10, so
  a rough figure).

The audio thread gets an immutable plan through one atomic pointer, crossfades to it over a fade and hands the
old one back through another (Spinel's way). The next one waits until that was collected. It never allocates, locks or
frees; the thread and address sanitizers find nothing (30,000 plans against a running player).

## Options

`Options` (Fade, Curve, Burst Guard) belong to the `Song`: every block has the same, they are heard without a new scan, and the session's child
`Song` holds what differs from the defaults (`fade`, `curve`, `guard`), with nothing scanned too. `ScanControl::setOptions` is an undo step,
`beginOptions` … `endOptions` one for a drag. An edit of a block, an undo and a scan's end close an open one first, so the history stays in the
order the levels were measured in. Set during a scan they go to the song without that scan as well.

- **Fade, 5 to 50 ms** (`fadesOf`, the one rule for the player and the display). Each fade is at most two thirds of its block, so a block always
  reaches its gain. Where the fades of two neighbours would meet, both take the shorter one: two equal, symmetrical fades never add up to more than one cut.
  At 10 ms neither limit ever acts, the shortest block being 15 ms.
- **Curve:** a raised cosine or a straight line, both in gain. No equal power: both sides are the same audio, and it would stand 3 dB over it half way.
- **Burst Guard, 0 to 40 ms** in steps of a column: `levelOf` reads the 1st largest column at 0, else the (guard / 5 + 2)th (*The level*). A new guard measures every block
  again from its columns.
- The fade from the live detector to the blocks and from plan to plan stays at 10 ms, raised cosine (`fadeSeconds`).

*Measured* as above (Wide, cuts to 24 dB, 48 kHz, Normal and Live): plateaus 5·10⁻⁸ everywhere, the input bit for bit between blocks; fades off by at most

| Fade | Smooth | Linear |
|---|---|---|
| 5 ms | 4.3·10⁻³ | 1.4·10⁻² |
| 10 ms | 9.0·10⁻⁴ | 5.4·10⁻³ |
| 25, 50 ms | 6.8·10⁻⁴ | 5.4·10⁻³ |

A line's corners are rounded over a hop or two, which no step or click comes from: 3rd-difference crest −76 dB or less with 5 and 50 ms, both curves (Wide; the
other shapes pass the gate). Tests: `HaliteTests_blocks "[options]"` (`HALITE_FADE_REPORT=1` prints the table), `HaliteTests "[options]"`.

## Is it still the scanned audio?

The player measures the input's peak per 5 ms column of song position and compares it with the scan's `Column::peak`, in dB.
Only **telling** columns count: those where the scan or the input (its gain taken out) is within 28 dB of the stretch's loud
level (the 95th percentile of its columns within 40 dB of the loudest) and over −60 dBFS. Silence so proves nothing either way.
Over the last 64 telling columns (at least 12), the median difference is the gain, and the mean distance from it, each at
most 20 dB, says how unlike the two are. Over **5 dB**: changed, the live detector takes over within a fade and the display
marks the place. Under **2.5 dB**: back to the blocks. A start, a jump, a new stretch and a newly scanned one trust the
scan again; an edited plan does not, its audio is the same. Columns are read at the hop they end in, so no block size moves the result.

*Measured* on 123 VCTK recordings of 4 speakers (430 s) and the 12 committed excerpts (35 s):

| Played | Taken for changed |
|---|---|
| the same; 12 dB louder or quieter; noise 40 or 30 dB under it; at 44.1, 48 and 96 kHz | 0 of 135 each |
| other words | 134 of 135 |
| the same words 20 ms later | 134 of 135 |
| 50, 100, 300 ms later | 135 of 135 each |

- **Marks:** `ScanControl` marks where the player reports a change. After a new scan, its undo or a restore it listens only
  once the audio thread has the new plan (`BlockPlayer::isWaiting`) and marks nothing from before that, or the old scan's verdict would come back.
- **How fast:** on the excerpts, which start in the voice, after 0.22 to 0.27 s (median), 0.35 s at the latest. It takes at least 60 ms of
  voice. What plays before that has the old blocks' cuts.
- **Once noticed** it stays so for 99.9 % of the time with other words, 86 % at 20 ms. The scanned audio again: back after
  0.28 s (median), 0.81 s at the latest.
- **The two misses are sung scales on one held vowel,** whose level hardly moves. The comparison hears level, not words.
- **Processing before Halite:** in the first model of this comparison (Python, 66 recordings) a 4:1 compressor put in front was taken for a
  change in 16, a 150 Hz low cut in 13. Then the live detector plays until the next scan.

## Finding the edges

`findBlocks` reads the scan's S, one value per history record, on the message thread:

1. **A running median over 5 ms.** S can jump by 10 to 30 dB for a millisecond or two where the noise cue or the body changes its mind. Such a
   spike would pull a block's edges in. The columns hold the cleaned curve too, and every level is read from them.
2. **Candidates are Learn's** (`EssCandidates`): runs of S over a floor, 20 ms of hangover, at least 25 ms long. The floor is -27 dB, 3 dB under Learn's: Learn wants
   the typical ess, a scan wants every one, and a quiet block costs nothing, since its cut is 0 until Threshold reaches it. Allround keeps Learn's
   floor and its 6 dB split.
3. **Edges:** from the peak outwards to where S passes 12 dB under it, dips up to the hangover crossed. S stands late at a start
   (averaging and the noise cue) and falls late at an end (B's release), so the start moves 20 ms earlier and the end 4 ms earlier.
4. **No two overlap:** each ess stays on its side of the quietest record between it and the next. An ess that the recording cuts runs to the
   end of the stretch, without a pad. Blocks lie inside the whole columns the recording fills.

A gap of 20 ms or less joins two esses ("s-t-s" with a short stop); a longer closure makes two blocks.

### Measured

`HaliteMeasure blocks`: the VCTK subset m1 (`tools/corpus/README.md`; 40 speakers, 1597 recordings, labels by pocketsphinx), each speaker's recordings as one take
through `HaliteChain` and its display history, as a scan collects them. Constants were chosen on tune only. The gates were set before measuring.
A token *has a block* when at least 15 ms of it (or half of it) lies in one. Edges are read per labelled ess, neighbouring sibilant labels as one,
against the block that covers most of it. *Energy edge*: where the power over 5 kHz (6 ms, no delay) passes half way in dB between
the ess and the quietest place within 60 ms, read from the audio alone.

| | Gate | Tune (48.7 min) | Holdout (47.6 min) |
|---|---|---|---|
| /s/ with a block | 95 % | 97.1 % | 98.5 % |
| all six with a block | 90 % | 93.3 % | 92.2 % |
| /z/, /sh/, /zh/, /ch/, /jh/ | - | 90.5, 96.8, 83.7, 95.3, 78.3 % | 90.3, 95.3, 74.7, 91.9, 62.0 % |
| start to label: median size, within 35 ms | 12 ms, 90 % | 10.7 ms, 91.7 % | 10.5 ms, 91.3 % |
| end to label: median size, within 35 ms | 12 ms, 90 % | 9.5 ms, **86.9 %** | 9.5 ms, **87.0 %** |
| start to energy edge: median, size, within 35 ms | - | -5.2, 7.5 ms, 98.2 % | -5.8, 7.5 ms, 98.8 % |
| end to energy edge | - | +0.5, 4.4 ms, 95.6 % | +0.6, 4.4 ms, 96.6 % |
| the *label* to the energy edge, start; end within 35 ms | - | 94.7; 89.3 % | 93.9; 90.4 % |
| blocks a minute; on a sibilant | - | 68; 69 % | 65; 69 % |
| cut over 1 dB on no sibilant, a minute | - | 3.1 | (6.1 by the peak, see *The level*) |
| the live detector's events over 1 dB on no sibilant | - | 12.4 | 9.3 |
| tokens with a live event at the default Threshold | - | 65.7 % | 61.2 % |

- **The end gate is missed** by 3 points on both halves, and no setting tried reaches it: 6 to 30 dB under the peak, ends moved by -16 to +2 ms and
  hangovers of 5 to 30 ms all stay at or under 88.1 %. The labels themselves are within 35 ms of the energy edge for only 89 to 90 %. Of the ends that
  are off by more than 35 ms (tune, edges 10 dB under the peak, no pads), half are a phrase's last ess, whose label takes in the fading tail, and a fifth are an ess into a /t/ whose
  release S runs into; four in five of all of them lie within 35 ms of the energy edge.
- **What is cut and is no ess** (tune, a minute): the release of a /t/ 1.5, places labelled silence 0.7 (breaths, and speech the aligner left out),
  /d/ 0.3, /dh f hh th/ 0.4 together. A third of these /t/ blocks are cut by over 4 dB. The user turns these off.
- **Missed** are mostly weak voiced ones: /z/, /zh/ and /jh/ whose S stays under the floor or passes it for less than 25 ms.
- Cold starts (each recording on its own, tune) add false cuts: 5.0 a minute, S standing high until the first voice.
- The holdout was read once. Two changes came after it, both checked on tune alone: the pads no longer apply where the recording cuts an ess (tune reads
  the same), and the level rule below. That rule moves no block and no edge, so every other holdout figure stands; what holdout's blocks cut was
  read by the old rule, their peak, and not again.

| Floor, shortest run (tune) | /s/, all | Blocks a minute | False cuts a minute |
|---|---|---|---|
| -25 dB, 25 ms | 94.9, 90.1 % | 61 | 3.1 |
| -26 dB, 25 ms | 96.5, 92.0 % | 66 | 3.1 |
| **-27 dB, 25 ms** | **97.1, 93.3 %** | **68** | **3.1** |
| -27 dB, 20 ms | 97.7, 94.8 % | 75 | 3.1 |
| -28 dB, 25 ms | 97.9, 94.3 % | 71 | 3.1 |

At the default Focus S in Allround is B alone; there the same pads put starts 6 ms before the energy edge and ends 5 ms after it.

### The level

A block's level is **the S it reaches for 20 ms in all, not its peak**. A fixed gain holds for the whole ess, while the live detector is at its deepest
only for a moment: with the peak a block took 1.4 dB more off an ess than Auto, and the short, sharp release of a /t/ was cut like an ess.

`levelOf` reads it from the 5 ms columns, their 6th largest (of fewer, the lowest), so the finder, a moved edge and a drawn block always agree. The 6th and not
the 4th, because a column holds its loudest record: a run of S that touches six columns fills four of them. Against the same rule read record by record
(tune, Voice, Range 8 dB):

| Level | At Threshold -17: false cuts a minute | esses cut over 1 dB, mean cut | loss over Auto's | At the Threshold for 3.5 dB mean cut: false cuts a minute |
|---|---|---|---|---|
| peak of the cleaned S | 8.2 | 62 %, 3.5 dB | +1.4 dB | 8.1 |
| 20 ms, record by record | 3.6 | 52 %, 2.8 dB | +0.3 dB | 5.1 |
| 4th largest column | 5.6 | 58 %, 3.1 dB | +0.8 dB | 6.7 |
| 5th | 4.1 | 55 %, 2.9 dB | +0.5 dB | 5.7 |
| **6th** | **3.1** | **52 %, 2.7 dB** | **+0.2 dB** | **4.9** |
| 7th | 2.3 | 49 %, 2.5 dB | -0.1 dB | 4.1 |

*Loss* is the Detect band's over the label, 4.04 dB as a block against 3.84 dB live (Wide), over esses that either cuts. The 7th does a little better still, but no longer
means 20 ms. The half-dB steps cost nothing that shows. In Allround the 6th agrees with the record-by-record rule as well (3.3 against 3.4 false cuts a
minute at -36 dBFS, 19.1 % of esses cut with both).

**The price:** at one Threshold a block cuts fewer esses than by its peak (52 against 62 % by over 1 dB), and its deepest cut is less than Auto's (4.1 against
5.6 dB): an ess that passes the threshold for a moment only stays as sung. Learn sets Threshold from peaks, so after Learn too Blocks is the milder one at the
weakest esses. A block shorter than 30 ms, or drawn mostly beside its ess, reads its lowest column and may come out with no cut; its trim still works.

**Burst Guard over its range** (columns read once more, tune, 2026-12-27; Threshold −17, Range 8 dB):

| Guard | Column | False cuts a minute | Esses cut over 1 dB, mean cut | Loss over Auto's |
|---|---|---|---|---|
| Off | 1st | 8.5 | 64 %, 3.5 dB | +1.4 dB |
| 5 ms | 3rd | 6.9 | 60 %, 3.3 dB | +1.1 dB |
| 10 ms | 4th | 5.6 | 58 %, 3.1 dB | +0.8 dB |
| 15 ms | 5th | 4.1 | 55 %, 2.9 dB | +0.5 dB |
| **20 ms** | **6th** | **3.1** | **52 %, 2.7 dB** | **+0.2 dB** |
| 25 ms | 7th | 2.3 | 49 %, 2.5 dB | −0.1 dB |
| 30 ms | 8th | 1.8 | 45 %, 2.3 dB | −0.4 dB |
| 35 ms | 9th | 1.5 | 42 %, 2.1 dB | −0.7 dB |
| 40 ms | 10th | 1.3 | 38 %, 1.9 dB | −0.9 dB |

To compare again: `--vary heldMs=0,10,20,30` (record by record, 0 the peak of the raw S) and `--vary heldColumns=1,3,4,5,6,7,8,9,10`.

`HaliteMeasure blocks --render in.wav OUT --edges file.lab` writes a voice as it is, Auto with Wide, as Blocks and with the edges of a label file.
Tests: `HaliteTests_blocks "[finder]"`.

## Scan, edits, session

`plugin/ScanControl` is the message thread's side: it owns the `Song`, collects the scan, makes every edit and its undo
step, publishes the `Plan` and keeps the session. It lives in the processor and polls 20 times a second, editor open or not.

### Scan

- **Source:** the display feed's history (S and the input peak per record) and its transport log, which gives each record
  its song position (`feed/NOTES.md`, *Clocks*). The records are read first and the log after them, so the log knows every
  change they saw. What the ring held before the press is not used.
- **A recording** is an unbroken stretch: a stop, a jump, a loop's end, a new sample rate, new `ScanConditions` or records
  the ring overwrote before they were read (a fast offline render) end it. A record that straddles a change is dropped.
- **Merged in pieces, each once.** Twice a second everything up to the last quiet place (S under the finder's floor for
  50 ms, twice its hangover) goes through `findBlocks` and `merge`; the next piece starts 8 ms before the cut, over one
  column. So blocks appear about half a second after they were sung, an edit made on one during the scan is never undone by the
  scan, and the cost does not grow with the song. On the committed corpus the longest wait for a quiet place is 0.24 s.
  Noise can keep S over the floor all along (Allround's -60 dBFS: hiss at -56 dBFS did, and no block came before the stop). After 5 s without a
  quiet place the quietest 50 ms of the later half serve, if they lie 12 dB under the loudest S.
  The first merge waits for 1.5 s, or there would be too little to tell another take by.
- **The end:** the transport stood still for 0.2 s (`TransportStarts`' rule: hosts drop "playing" at a locate), or no
  record came for 0.3 s after a stop was reported (hosts stop calling; Normal's last 10 ms are then missing), or for 1.5 s
  without one.
- **Settling, 0.5 s:** after a transport start or a jump the detector starts afresh, and until it has settled an earlier scan's
  result stays; where there is none, or it is of other audio, the new one counts. The blocks' level against that of a detector that had run from the recording's
  start (committed corpus, starts every 41 ms): 3.5 dB off in the first 0.1 s (at most 16), 0.3 dB from 0.2 to 0.4 s
  (at most 3.5), 0.06 dB from 0.5 s (at most 1, two of a column's steps).
- **A host that gives no song position** never plays for Halite, so a scan stays armed.

Measured through the processor (`ScanTests.cpp`; 44.1, 48 and 96 kHz, Normal and Live, blocks of 1 to 1024 samples): a click lies in the
5 ms column it was sung in, a block's end within a record (0.7 ms) of the finder on the bare detector's hops, its start in
the median too; a start alone can differ by a few ms, since S at an onset depends on where the noise cue's grid falls.

### Merging

- **What stays:** blocks outside the scan, blocks its start or end cuts while the audio is the same, and what is known of
  the same audio in the settling time. An ess the *earlier* scan's end cut off is replaced by the whole one, settling or not.
- **Which is which:** a new block is the old one it overlaps most, or whose start is within 30 ms. It keeps the id, and on the
  same audio the trim, off and the user's edges. A touched block that is not found again stays;
  untouched ones go. The user's edges stand against a found neighbour's, which gives way.
- **The same audio:** the peaks of both scans' columns, 0.1 s around the block, less their median difference over 2 s either
  side (a new gain is no change); on average within 2.5 dB is the same. Under 60 columns nothing can be told, and the edits stay.
  Every block the scan touches gets its level from the columns there now, as an edit of its edges does.
  A scan compares with the columns from before its recording began (`Comparison`), not with those it has just written. On the committed corpus's
  sibilants: 660 of 660 told as the same through gains of -12 and +6 dB and shifted record grids, 0 of 558 other places taken for it.
- **Changed settings:** `Song::outdated` marks what was scanned with other settings and not since, so the display goes on asking until all
  of it is scanned again. Same Detection: those blocks play on. The other Detection has another unit: levels there become unknown (-96 dB), the plan leaves
  the place to the live detector, and the user's trims wait there for the next scan.

### Edits and undo

Each call is one step; `beginEdit` … `endEdit` makes a drag over many blocks one. A step holds only the blocks it changed, before
and after, and acts on those ids, so undoing an edit never brings back an old scan. **A scan is a step too**: it can
cost edits (another take), and undo is the way back. It holds the song before and after. Edits made while it runs come before it in the history and are
made on the song without it as well, so undoing the scan leaves them; a block drawn where only that scan has been goes with it. Undoing an *older* scan ends the running one. Ids are never
given twice. A step of a session that a restore has replaced does nothing. Edges stay inside the scanned stretch; nothing can be drawn where nothing is scanned,
since the live detector works there. Times are kept to 1 µs and levels to 0.01 dB, what the session's text holds.

### Session

`blocksOn`, `blockShape` and the song join only what is saved, as the latency mode does; the live tree never holds them, so no
preset, A/B or tree copy carries them, and a session that never used Blocks saves the bytes it always did. No parameter moves with an edit, so the host
is told after each step that there is something to save (`sessionChanged`, `HaliteProcessor::unsavedChange`; a drag once, at its end). The message thread publishes the song after every change as an immutable copy under a
lock; a save on any thread reads that one. A restore on any thread reads the song, swaps the copy and hands the plan to the
player under the same lock, so an offline render without a message loop plays its blocks from the first sample; the message
thread takes the song over in its next message or call, and an edit it was making on the old one is dropped. The audio thread never takes the lock.

The child `Song` holds the conditions, `nextId`, `blocks` as text (`id start end level`, then only what applies: `trim=-2.50 off hand edges found=1.000000,1.200000`;
separated by `;`), `outdated`, and per stretch `first`, `count` and `columns` (all peaks, then all S, each as differences, gzip, base64). Reading leaves out what is damaged,
out of range or overlapping; at most a day of columns and 200000 blocks are read, and memory grows with the data that really comes out, never by a stated size.

Five minutes, 497 blocks: 113 KB in the session (1 KB without); an edit 0.1 ms, a save after it 1.7 ms (4.5 to 7.4 ms if a scan changed the columns:
those an edit left alone are not packed again), further saves 0.8 to 1.6 ms, a restore 1.9 to 3.1 ms (by the machine's load). An hour, 5997 blocks: 1.3 MB, a save after an
edit 14 ms, a restore 25 ms, a drag of all blocks 22 ms a move, no poll of a scan over 6 ms.

Tests: `HaliteTests_blocks "[songedit]"`, `HaliteTests "[scan]"` (`HALITE_SCAN_REPORT=1` prints the session's figures).

## Parts

| File | Does | Thread |
|---|---|---|
| `Blocks.h` | the types and the cut rule every part shares | any |
| `BlockFinder` | S and peaks per hop of one stretch → blocks and columns | message |
| `SongEdit` | merge a new stretch into a `Song`, edit operations, `Plan` from a `Song` | message |
| `BlockPlayer` | the cut per hop, the comparison, plan changes | audio |
| `plugin/ScanControl` | collects the display feed's history while the song plays, owns the `Song`, undo, session | message |
| `plugin/SongState` | the `Song` as the session's text and back | any |
| `ui/BlocksView` and the sidebar | the display and the edits | message |
