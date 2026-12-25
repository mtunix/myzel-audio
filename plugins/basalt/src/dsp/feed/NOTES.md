# Feed: what the display and the meters read

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The editor draws the Timeline, the curve's dot, the live histogram and the meters from one lock-free
feed the chain writes on the audio thread: `dsp::DisplayFeed`, owned by `BasaltChain`. Built in M4 on
`common/dsp/RecordRing.h`, after Halite's and Galena's. Tests: `BasaltTests "[feed]"`; what the
editor makes of it, `"[display]"`.

## Columns

A column summarises `columnSamples()` host samples: 32 up to 50 kHz, doubling above, so it lasts
0.64–0.73 ms at every rate. The ring holds 32 768, over 20 s; the Timeline shows at most 10.

| Field | What | Used by |
|---|---|---|
| `inPeak`, `inPower` | the latency-aligned input: largest \|sample\|, mean square, per audio channel | Timeline, In meter |
| `outPeak`, `outPower` | what the plug-in sends, after Output and Bypass | Timeline, Out meter |
| `keyPeak`, `keyPower` | what the detectors hear, after the key EQ and the stereo matrix; the louder channel | histogram, the curve's dot |
| `reductionDb`, `liftDb` | the largest reduction and the largest lift applied, both ≥ 0 | Timeline, Reduction meter, the dot |

- **In time:** input, output and reduction are the same samples before and after the gain cell, so a
  column whose input passes Threshold shows the reduction that answered it.
- **Both signs** are kept apart because Upward lifts one part of a column and leaves another.
- **Mono** repeats channel 0, so a reader never asks.
- **A new sample rate** restarts the ring at 0 and bumps `epoch()`; a new block size does not.

## The key's spectrum

`writeKey()` stores the raw key before the key EQ, sample by sample, only while the Key EQ panel is
open (`setKeyWanted`): the panel draws the EQ's response over the sound it is about to cut. Both
channels go through one complex FFT in the editor.

## Levels on the display

A column's 0.7 ms is shorter than a bass cycle, so its mean square is not a level. `DisplayModel`
smooths the key's power with a 10 ms one-pole before the dot and the histogram read it: a steady 50 Hz tone
then sits in one bar, and the dot rides on the drawn curve. The learned histogram counts the capture's
own frames through the same smoothing, once.

## Cost

The feed is two passes over the block for input and output and one per detector channel; `BasaltMeasure
perf` includes it (`PLAN.md`, *Performance budget*). Peak and sum of squares keep four lanes by position in the
column and join them at its end: one running float sum is a chain the processor cannot overlap, twice the cost
(0.019 % against 0.010 % of a core in a benchmark of its own). Lanes go by position, so the figures do not depend
on the block size. An editor that is closed costs nothing more: the
columns are always written, the key's samples only while wanted.
