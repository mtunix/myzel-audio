# Learn: the capture and the solve

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

Learn (`PLAN.md`, *Learn*) hears 8 s of the key and finds the Threshold at which the current model
gives **Target**. Three parts: `KeyCapture` (audio thread) and `LearnSolver` (message thread) here,
`src/plugin/LearnControl` around them (the button, the undo step, the states the editor shows).
Built in M3. Tests: `BasaltTests "[learn]"`; gates: `BasaltMeasure learn` (the committed excerpts),
`corpuslearn` (the full corpus).

## The capture

- **What:** what the detectors hear, that is the key (input or side chain) after the key EQ and the
  stereo matrix, per detector channel. A frame is one millisecond: the largest magnitude and the
  mean square. 8000 frames, allocated with the plugin and never again.
- **Frame edges** are rounded from the start of the capture, so 44.1 samples a frame stay a
  millisecond over all 8 s.
- **Handshake:** `request()` bumps a counter; the audio thread sees it at its next block, marks the
  capture running (its counts cleared first), then the request served. A reader takes `captureId()` before `phase()`: once the
  id is its request's, the phase is that capture's. A finished capture is not written again until
  the next request, so the message thread reads the frames without a lock.
- **It starts over** when what the detector hears changes under it: the stereo mode or bus, the key's source, the key
  EQ (a filter that is off, or a bell at 0 dB, has no frequency to change), the sample rate. Frames of two meanings
  must not mix. While key filters are automated it therefore never ends. The settings a capture was heard with travel
  with it (`KeySettings`), and if they are not the ones set when the solve starts, it listens again.
- **A stopped host** leaves it waiting; after 500 ms without progress `isWaitingForAudio()` tells the editor.

## Which frames count

A frame's level is the louder channel's mean square on the detector scale (a sine reads its peak).

- **Compressors:** the frames above the capture's median level, the loud half. With digital silence in more than half
  of the capture the median is the silence, and the frames that sound are the ones that count, fewer than half. A steady tone whose frames all
  sit on the median has no louder half: then the frames at it count.
- **Upward:** the frames above Floor and at or below the median of those, the quiet half.
- **Too quiet:** fewer than 2 s of frames above −60 dBFS. Threshold stays and the status line says so.

The mean is over samples of the model's reduction in those frames, the larger of the two channels
(for a lift the larger lift). With Look-ahead the model reads the key early, so each reduction is
counted against the frame that much earlier.

## The solve

**The plug-in's own model, on a rebuilt key.** Each frame becomes 16 samples at 16 kHz: one at the
frame's peak, 15 at the level that keeps its mean square. `Engines.h` builds the engine the chain
would run, prepared at 16 kHz, with the settings of the moment the capture ended. So peak, RMS and
blended detectors each find their own envelope in one capture, feedback loops run as they are, and
no model has a second implementation to keep in step (Settled 85).

- Rejected: an envelope entry point in the model interface, as M1 had planned (six more code paths,
  each needing its own check against the audio path); keeping 8 s of raw key (768 000 samples at
  96 kHz, and a solve as many times slower).
- **Search:** the mean falls as Threshold rises (rises, for Upward), so the solver checks both ends of
  the range, then bisects −60 … 0 dB to 0.05 dB: 11 more runs. If even the end where the model does the most does
  not pass Target by 0.05 dB (Ratio near 1, a Range no larger than Target), the outcome is *out of reach*; if the
  other end still gives more (a signal far over full scale), *too much*. Threshold stays in both. Without the margin
  a Range a hair over Target was met by a Threshold far under everything (review: FET at −59.97 dB).
- **No stall:** `LearnControl` runs solver steps for at most 8 ms a timer tick (a step is one run of
  the model), 30 ticks a second.

## Around it (`LearnControl`)

`start()` asks for the capture; a second press of the button cancels it. The result moves Threshold as one
host gesture inside one undo step. The outcome (learned, too quiet, out of reach, too much) stays on the
display until the next edit: a gesture on any sound parameter, from a control, a preset or an undo.
Host automation, Bypass and Listen are not edits. Nothing runs on its own and nothing is stored.

- **While a gesture is open** on a sound parameter it does not solve or apply: the result would land inside
  the user's gesture and undo step. An edit during the solve drops it, and it solves again for the new settings.
- **A restored session** ends it: a capture begun before is not that session's. A host may restore on any thread, so
  the restore only raises a flag (`cancelSoon`), before it sets a value; `service()` reads it first, and again
  before it would apply a result.

## Measured in M3

Learn's own settings are the defaults (Threshold learned, Target 3 dB) for each engine. The error is
the mean reduction of the **real chain on the real audio** over the same frames, less Target
(`BasaltMeasure corpuslearn`, 48 kHz; up to three 8 s windows per file, so passages of one recording are not independent). Recordings are split into a
tune and a held-out half; the sources of the committed excerpts are never in the held-out half.

| Engine | Tune: median, 95 %, worst \|error\| (247 solved, 25 too quiet) | Held-out (180 solved, 10 too quiet) |
|---|---|---|
| Clean | 0.016, 0.046, 0.079 dB | 0.015, 0.048, 0.090 dB |
| VCA Peak | 0.008, 0.016, 0.025 dB | 0.007, 0.017, 0.020 dB |
| VCA RMS | 0.010, 0.028, 0.042 dB | 0.008, 0.027, 0.039 dB |
| FET | 0.045, 0.108, 0.139 dB | 0.054, 0.113, 0.142 dB |
| Opto | 0.009, 0.024, 0.035 dB | 0.008, 0.024, 0.028 dB |
| Vari-mu | 0.011, 0.038, 0.063 dB | 0.013, 0.038, 0.059 dB |
| Upward | 0.008, 0.023, 0.040 dB | 0.008, 0.020, 0.030 dB |

The gate's frames are found apart from the solver since the review: the louder half by rank, of what Listen › Key
plays, digital silence left out. Every passage of both halves lies within the gate's ±1 dB (it asks for 90 %). FET is the least exact
because its 20 µs … 800 µs attack is shorter than a rebuilt sample's 62.5 µs grid can follow, and its
in-cycle modulation is not in a millisecond's figures at all.

**The held-out half was run once, on 2026-12-25,** after everything above was settled. It does not
steer anything; a later change to Learn needs a new split, or says that the half has been seen. Changed since (the review): both ends
of the range are checked, with a margin, and a key EQ change starts the capture over. Neither touches a solve that
succeeds: the tune half's figures are the same within 0.004 dB.

## Auto Gain's reference

The same corpus settles Auto Gain's −18 dB (`PLAN.md`, *Auto Gain*): after Learn at Target 3 dB, the
output's integrated loudness (BS.1770-5) against the input's, at the defaults with Auto Gain on.

| Reference | Clean, tune half, median |
|---|---|
| −19 dB | −0.99 LU |
| **−18 dB** | **−0.24 LU** |
| −17 dB | +0.51 LU |
| −16 dB | +1.26 LU |

On the 12 committed excerpts alone, `corpuslearn`'s default tier, the median is −1.87 LU and the gate's row fails: too few
recordings, a third of them mixes and bass. The gate is the tune half's.

−18 dB stays, chosen on the tune half. **Held-out: +0.13 LU** (the gate: ±1.5 LU). The median is all a static make-up can
promise: the 10–90 % span is −3.0 … +5.6 LU, and by source the held-out medians run from bass −3.1,
mixes −2.9 and DI guitar −2.2 over kick −0.1 and vocals +0.6 to speech +4.2, overheads +6.6 and
snare +7.8. Probably (not tested) drums come out louder because the loud half of a drum
track is mostly decay: 3 dB there takes far less off the hits that set its loudness.

Other models, reported (tune / held-out median): VCA Peak −2.85 / −2.71, VCA RMS +1.34 / +1.59, FET
−0.54 / +0.13, Opto +0.60 / +0.62, Vari-mu −1.28 / −0.34, Upward +0.14 / +0.36 LU.

## Not verified

- Learn against a listener's own setting: the gate says it reaches Target, not that Target is what
  someone would have dialled in.
- The corpus is one album plus guitars and speech (`tools/corpus/README.md`, gaps): no electronic
  material, no room microphones.
