# Feed: what the scope and the meters read

The editor (M2) draws the scope (input and kept waveform, the Ceiling line) and the meter strip
(input, clip, output) from one lock-free feed the chain writes on the audio thread:
`dsp::ScopeFeed`, owned by `GalenaChain`, reached through `GalenaProcessor::getChain().feed()`.
Built in M1 (PLAN.md, *Milestones*); tests `GalenaTests "[feed]"`.

## Columns

A **column** summarises `columnSamples()` host samples of audio as it leaves the plugin:
32 samples up to 50 kHz, doubling above (64 to 100 kHz, 128 to 200 kHz), so a column lasts
0.64–0.73 ms at every rate. `ScopeColumn` holds, per channel (`[0]` left, `[1]` right; mono repeats
channel 0 in `[1]`), linear amplitudes:

| Field | What | Use |
|---|---|---|
| `inputMax`, `inputMin` | the signed extremes of the **latency-aligned input** (the sanitised input delayed by T, what the clip received) | the scope's input trace, the input meter |
| `keptMax`, `keptMin` | the signed extremes **after the safety clip**, before Auto Gain and Output | the scope's kept trace; never past `ceiling` |
| `keptRms` | RMS of the kept signal over the column | a level trace if M2 wants one |
| `outputPeak`, `outputRms` | the largest \|sample\| and the RMS of what the plugin **sent** (after Output, Delta, Bypass) | the output meter |
| `ceiling` | c the safety clip used at the column's last sample (smoothed, delayed with the audio) | the Ceiling line under the traces |

The three signals line up in time: input and kept are the same samples before and after the clip,
so a column whose input peak passes the Ceiling shows the kept peak at it. `ScopeFeed::clipDb (column)`
gives the **Clip meter**: 20 log₁₀ (input peak / kept peak) of the louder channel, 0 dB when nothing
was clipped, at most 60 dB. It counts curve and safety clip together (what Galena took off the peaks),
not the gain Auto Gain adds back.

`ScopeFeed::ceiling()` is the smoothed Ceiling **now**, not delayed: the value of the knob as it
glides, for the dashed line the user drags. The columns carry the delayed one.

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

- **One writer, any number of readers**, nothing waits (Halite's `HopHistory` pattern,
  `../../../../halite/src/dsp/feed/NOTES.md`): the ring is `ColumnRing::capacity` = 2¹⁵ columns of
  atomics (21.8 s at 48 kHz), allocated once with the chain. A reader keeps its own cursor (a column
  number); `read()` copies up to `maxColumns` columns from it and moves it on.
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
