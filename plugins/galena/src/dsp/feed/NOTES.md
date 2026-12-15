# Feed: what the scope and the meters read

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The editor (M2) draws the scope (input and kept waveform, the Ceiling line) and the meter strip
(input, clip, output) from one lock-free feed the chain writes on the audio thread (and Learn reads
its own peak: *Learn*):
`dsp::ScopeFeed`, owned by `GalenaChain`, reached through `GalenaProcessor::getChain().feed()`.
Built in M1 (PLAN.md, *Milestones*); tests `GalenaTests "[feed]"`, Learn's `"[learn]"`.

## Columns

A **column** summarises `columnSamples()` host samples of audio as it leaves the plugin:
32 samples up to 50 kHz, doubling above (64 to 100 kHz, 128 to 200 kHz), so a column lasts
0.64–0.73 ms at every rate. `ScopeColumn` holds, per channel (`[0]` left, `[1]` right; mono repeats
channel 0 in `[1]`), linear amplitudes:

| Field | What | Use |
|---|---|---|
| `inputMax`, `inputMin` | the signed extremes of the **latency-aligned input times Input's gain g** (the sanitised input delayed by T, as the clip received it, on the Ceiling's scale) | the scope's input trace, the input meter |
| `keptMax`, `keptMin` | the signed extremes **after the safety clip, times g**, before Auto Gain and Output | the scope's kept trace; never past `ceiling` |
| `keptRms` | RMS of the kept signal over the column | a level trace if M2 wants one |
| `outputPeak`, `outputRms` | the largest \|sample\| and the RMS of what the plugin **sent** (after Output, Delta, Bypass) | the output meter |
| `ceiling` | the Ceiling c at the column's last sample (smoothed, delayed with the audio) | the Ceiling line under the traces |

**On the Ceiling's scale** (PLAN.md Settled 111): the chain clips the raw input x at c' = c / g
(`../clip/NOTES.md`, *Input: the effective Ceiling*); the feed stores x and the kept signal times g,
each sample by the g it was clipped with, and c, so the columns read as the Input-scaled signal g·x
against the Ceiling the knob shows, and an editor draws them as they come, with no scaling of its
own. At Input 0 dB g is exactly 1 and the columns are the raw samples bit for bit. g · c' never passes c
(c' is stepped down where the quotient's rounding would put it over: PLAN.md Settled 117), so no kept
extreme passes `ceiling`.

The three signals line up in time: input and kept are the same samples before and after the clip,
so a column whose input peak passes the Ceiling shows the kept peak at it. `ScopeFeed::clipDb (column)`
gives the **Clip meter**: 20 log₁₀ (input peak / kept peak) of the louder channel, 0 dB when nothing
was clipped, at most 60 dB. It counts curve and safety clip together (what Galena took off the peaks),
not the gain Auto Gain adds back.

`ScopeFeed::ceiling()` is the smoothed Ceiling c **now**, not delayed: the value of the knob as it
glides, for the dashed line the user drags. The columns carry the delayed one.

## Learn

Learn (PLAN.md, *Controls*, Settled 112) reads the processor, not the feed:
`GalenaProcessor::resetLearnPeak()` and `learnPeak()`, both lock-free from any thread, over a
`dsp::LearnPeak` (`LearnPeak.h`) the audio thread feeds at the top of every `processBlock`.

- **What:** the raw input's sample peak, linear: before Input and before the chain's sanitising,
  the louder channel (mono: its one), the running maximum since the last reset; Bypass changes
  nothing. NaN counts for nothing; ±inf counts as 1000 (+60 dBFS, the chain's largest input).
- **Reset:** `resetLearnPeak()` bumps a request counter; the audio thread sees it at its next block,
  starts from 0, measures that block and then marks the request served. Until then `learnPeak()`
  reads 0, so a reader never sees a peak from before its own reset (the audio thread stores the peak
  before it marks the request served; a reader loads the request, then served, then the peak; both
  atomics lock-free, asserted). No audio (a stopped host) leaves it at 0. `[learn]` also runs the
  handshake across two threads: 2 000 resets between loud and quiet blocks, never a loud read after one.
- **To an Input:** `params::inputForPeak (peak)` (`src/plugin/Parameters.h`): −peak dB rounded down
  to 0.1 dB (the peak lands at 0 dBFS or under it by less than a step, never over: PLAN.md Settled 118),
  within ±24 dB, nothing under `params::learnFloorDb` (−60 dBFS). The editor writes it to the
  `input` parameter inside its gesture; the processor never moves a parameter itself.
- **Cost:** an absolute value and a compare per sample and channel, two atomic stores per block.

## Draining

```cpp
const auto& feed = processor.getChain().feed();
std::int64_t cursor = 0;            // the reader's own; 0 or feed.columns().oldest() to start
std::uint32_t epoch = feed.epoch(); // compare every frame

ScopeColumn buffer[256];
if (feed.epoch() != epoch) { epoch = feed.epoch(); cursor = 0; /* clear the scope */ }
for (int n; (n = feed.columns().read (cursor, buffer, 256)) > 0;)
    draw (buffer, n);               // oldest first; cursor moves past them
```

- **One writer, any number of readers**, nothing waits: the ring is `ColumnRing`, the shared
  `RecordRing` (`common/dsp/RecordRing.h`, Halite's history the other user; its tests in Halite's
  suite, `[ring]`), `ColumnRing::capacity` = 2¹⁵ columns of atomics (21.8 s at 48 kHz), allocated once
  with the chain. A reader keeps its own cursor (a column number); `read()` copies up to `maxColumns`
  columns from it and moves it on.
- **A slow reader** gets the newest columns: a cursor older than `oldest()` (the newest
  `capacity − 2048` columns) moves up to it; columns the writer overwrote during a copy are dropped
  from the front of what `read()` returns. A cursor past `count()` stays at `count()`.
- **A new sample rate** (`prepareToPlay` at another rate) restarts the column numbers at 0 and
  bumps `epoch()`; `columnSamples()` may change with it. A reader that sees a new epoch starts again
  from 0. The same rate again keeps counting.
- `sampleRate()`, `columnSamples()`, `channels()` (1 or 2) and `ceiling()` are atomics, readable
  from any thread.

The chain also publishes `GalenaChain::status()` (`ChainStatus`, atomics): `liveFactor` and
`renderFactor` (the factor index in effect after the rate cap, for the menus: PLAN.md Settled 27),
`runningFactor` (the engine heard now), `filter`, `latencySamples`.

## Costs

The writer's cost is a min, max and square per sample and channel for three signals, and 15
atomic stores per column; not measured on its own, it is inside the whole chain's 0.10 % of a core at
Off (48 kHz stereo, `[.perf]`). The reader copies only what it asks for.
