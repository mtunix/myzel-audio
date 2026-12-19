# Voice DSP: filters, drive, envelopes, LFOs, the matrix's evaluation

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

What the implementation in this folder adds to `../NOTES.md` (*The voice*, *Mod matrix*,
*Click-free events*), which stays the design. Built in M1 part a; tested in `tests/voice/`
(`AgateTests_voice`). Every figure below is from that suite in C++ unless it says *simulation*.

| File | Holds |
|---|---|
| `Voice.h` | the interfaces the engine sees (`VoiceProcessor`, `InstrumentModulation`, `VoiceFactory`) |
| `VoiceDsp.h/.cpp` | `SamplerVoice`, `MonoLfos`, the factory |
| `VoiceFilter.h/.cpp` | `FilterSlot` (twelve kinds), `FilterBank` (routing, blend) |
| `Drive.h/.cpp` | the drive stage |
| `Envelope.h` | `Segment` (the segment law) and the DAHDSR |
| `Lfo.h` | shapes, rate, fade, the running phase |
| `Matrix.h/.cpp` | `CompiledMatrix`: compile on the message thread, evaluate on the audio thread |
| `Smoothing.h` | `TwoPole`, `Fade`, the raised cosine |

## Structure

- **Ticks.** `tick()` runs at every point of the absolute 16-sample grid: the matrix, the LFOs,
  ENV 2 and 3, every coefficient. `render()` may be called with any piece of a tick; it renders in
  chunks of at most 64 samples. ENV 2, ENV 3 and the LFOs are read only at ticks, so they advance at
  the next tick by the samples rendered since (`Envelope::advance (n)`, `Lfo::advance`), in closed
  form: a segment moves by α^n, not n recursions. Per-sample and per-tick advancing agree within
  10⁻⁹ (gated; about 10⁻¹⁵ measured) with the same stages at every tick, for curves −1…+1, a time
  change, a sustain ramp and the release.
- **Per sample:** the drive's amount, the blend, ENV 1 and its smoother, the start ramp, the kill
  fade and the two gain smoothers. Everything the matrix reaches is per tick (the *Level* and *Pan*
  targets reach the static gains, which glide through their smoothers).
- **Gate 1.** A neutral stage is skipped, not run at unity: drive 0 and both filters Off skip the
  shaping; a settled unit gain copies; a gain of exactly 1 inside the per-sample path passes the
  sample unmultiplied (x·1.0f would flush a denormal under DAZ). The voice that replaces is the
  bus's first, so −0.0 and denormals reach the output. Tested mono and stereo, segments 1, 7 and 16,
  replace and add, with the three default slots present.
- **Gate 7.** A zero gain writes +0.0 (replace) or adds nothing, as an ended voice does, so where a
  voice ends inside a segment never shows in the sign of a zero. The drive's warm-up history is
  kept whatever the drive does, so it never depends on where a segment ended. A busy stereo voice
  (drive, LP 24 and the ladder at a 0.7 blend, ENV 2 with a delay and a curve, three LFOs, five
  slots moving cutoffs, drive and blend, a gain step and a release) renders the same bits at segment
  sizes 1, 3, 7, 13 and 16.

## Filters

`FilterSlot` holds the coefficients for both channels and runs the two channels interleaved in one
loop, states and coefficients copied into locals (through members, every store to a sample could
alias them and force a reload per sample; the copies took the stereo row of two LP 24 from 110 to
78 cycles, *Cost*). `SvfState::process` is
`TptSvf::process` to the bit (tested). *(M1b)* The bank runs both slots' SVF sections in one fused
loop on two-lane doubles (`FilterBank::processFused`, `Pair.h`; *Cost*); a ladder in either slot
takes the per-slot path above. The fused loop matches the slots run one at a time to the bit for
all 12 × 12 kinds, both routings, mono and stereo (tested).

- **Against the bilinear design:** every kind within 0.01 dB to 0.45·fs at r = 0, 0.5 and 1,
  cutoffs 100 Hz, 1, 4 and 12 kHz, at 44.1, 48 and 96 kHz.
- **Against the analogue prototype** (PLAN's gate: passband, f ≤ 0.4 × Nyquist, r = 0): LP and HP
  12 and 24 pass ≤ 0.1 dB at cutoffs 100 Hz … 4 kHz at 44.1, 48 and 96 kHz. **The ladder passes to
  3 kHz only**: at 4 kHz it measures 0.101 dB at 48 kHz and 0.121 dB at 44.1 kHz (four poles warp
  more than two SVF sections). The test gates it to 3 kHz; PLAN's 4 kHz needs the ladder named
  out (*Proposed changes*).
- **The warping** (`[.report]`), |digital − analogue| in dB where the prototype is above −3 dB, at
  48 kHz, r = 0, f ≤ 9.6 kHz:

  | Filter | fc 100 Hz | 1 kHz | 2 kHz | 4 kHz | 6 kHz | 8 kHz | 12 kHz |
  |---|---|---|---|---|---|---|---|
  | LP 12 | 0.000 | 0.003 | 0.011 | 0.043 | 0.097 | 0.176 | 0.423 |
  | HP 12 | 0.000 | 0.005 | 0.021 | 0.082 | 0.185 | 0.252 | 0.000 |
  | BP 12 | 0.000 | 0.029 | 0.113 | 0.499 | 0.618 | 0.553 | 1.417 |
  | LP 24 | 0.000 | 0.003 | 0.012 | 0.048 | 0.110 | 0.199 | 0.349 |
  | Ladder | 0.000 | 0.006 | 0.025 | 0.101 | 0.231 | 0.410 | 0.921 |

  The simulation's table in `../NOTES.md` agrees to the second decimal.
- **The ladder's feedback is k = 4.2·r**, not 4·r. At k = 4 the linear loop is on its edge, and the
  tanh's slope below 1 at any non-zero level makes a ring decay: at 5 kHz a kick's ring fell from
  0.0128 to 0.0043. With 4.2 the loop crosses the edge near r = 0.95. At
  r = 1 a kick of 0.5 grows into a steady oscillation at the cutoff (gated within 2 %; at 110 Hz,
  1 kHz, 5 kHz and 15 kHz, 44.1–192 kHz, measured within 0.5 Hz), its peak 0.107 at the filter's
  output (0.084 at 15 kHz, 44.1 kHz), the same at 1 s and 2 s within 1 %; at r = 0.9 it dies below
  10⁻⁶; a kick of 1000 stays below 2. At a small level the ladder is the linear ladder with that k.
  Rejected: k = 4·r (no self-oscillation, which a character ladder is expected to have).
- **Stability:** full-scale noise through every kind at r = 0, 0.5, 0.9 and 1 while the cutoff
  sweeps 20 Hz → the top → 20 Hz over 0.5 s, updated per tick, at 44.1, 48, 88.2, 96, 176.4 and
  192 kHz: finite, the ladder's peak below 4 (the SVFs' below the +26 dB of Q 20 stacked with a
  bell), and every kind but the self-oscillating ladder below 10⁻³ in the last 4800 samples of
  the silent tail.
- **A type change** crossfades over 5 ms (`../NOTES.md`): LP 12 → HP 12 at 1 kHz on the 220 Hz
  sine measures −83.6, −86.2 and −104.3 dB at 44.1, 48 and 96 kHz (reported).
- The cutoff is kept in semitones per tick and turned into Hz only for filters that run.

## Drive

- **The stage** is `../NOTES.md`'s: `tanh (d·x)/tanh d`, d = 63·u², first-order ADAA (the midpoint
  below |Δx| < 10⁻⁵), inside `myzel::dsp::Oversampler2x`. `log cosh` takes `log1p (2·sinh² v)`
  below |v| = 1, where the ADAA's differences need its low bits, and `|v| + log1p (e^(−2|v|)) −
  log 2` above (no overflow); tested against long double.
- **The amount and the blend glide** through `TwoPole` smoothers of 1 ms, as the gains do. Rejected:
  a linear ramp across the tick, whose corners measured −23 dB on a full step (`../NOTES.md`,
  *Clicks*).
- **Warm start.** While the drive is off the voice keeps its last 128 input samples per channel;
  when the drive switches on mid-note the stage is reset and run over them first, output discarded,
  so the half-bands' state matches the signal. From zero state the IIR half-bands rang near Nyquist
  and the 2 ms crossfade measured −28 dB at 44.1 kHz; warm, −68.0 dB (on) and −82.9 dB (off) at
  44.1 kHz, −74.5 / −85.0 at 48 kHz, −80.6 / −101.5 at 96 kHz. Rejected: a cold start, and a FIR
  half-band (no ringing from zero state, a delay the dry path would have to match).
- **Switching off** freezes the amount at the value it reached and fades the driven path out.
- **Aliasing through the built stage**, 48 kHz, sine 0.5, worst non-harmonic line below 20 kHz,
  dB re the fundamental (the simulation's 2× columns used a FIR resampler):

  | f₀ | d (dB) | naive | ADAA1 | 2× | 2× + ADAA1 | simulation 2× + ADAA1 |
  |---|---|---|---|---|---|---|
  | 1 kHz | 24 | −57.8 | −63.9 | −133.5 | −144.6 | −118.8 |
  | 1 kHz | 36 | | | −53.3 | −66.1 | −66.0 |
  | 2.5 kHz | 12 | | | −150.6 | −148.3 | −134.3 |
  | 2.5 kHz | 24 | | | −61.2 | −74.4 | −74.4 |
  | 2.5 kHz | 36 | | | −33.0 | −46.1 | −46.1 |
  | 5 kHz | 12 | | | −103.9 | −125.0 | −101.3 |
  | 5 kHz | 24 | | | −37.2 | −56.1 | −56.1 |

  Naive and ADAA1 match the simulation to 0.1 dB on every row (shown once); the test gates the 1×
  columns within 3 dB of it and 2× + ADAA1 at most 3 dB above it.

## Envelopes

- `Segment` is the segment law of `../NOTES.md`; every segment within 10⁻⁹ of its closed form at
  c = −1, −0.5, 0, 0.5, 1; c = +1 equals the overshoot form; arrival exact.
- **ENV 1's smoother is a two-pole**: two one-poles in series, τ = 0.5 ms each, starting at the
  envelope's first value; it snaps to zero once ENV 1 has ended and it is below 10⁻⁶ (−120 dB),
  which ends the voice. The design's one-pole left a corner where the release starts: at the
  sine's worst phase (release at its peak) the 2 ms floor through a one-pole measures −46.5 dB at
  44.1 kHz and −47.9 dB at 48 kHz (simulation; `../NOTES.md`'s −69.0 dB was at a benign phase), and
  the built voice failed the gate at −57.0 dB. Two poles of 0.5 ms: −73.3 dB at the worst phase
  (simulation); the built voice's release −77.6, −80.0 and −98.0 dB at 44.1, 48 and 96 kHz. Its
  delay is 1 ms against the one-pole's 0.5 ms. Rejected: one pole of 0.5 ms (fails), two of 1 ms
  (−82.5 dB, more delay than the gate needs), a linear release (−62.4 dB through a one-pole, too
  close to the gate).
- Click gate through the voice (`[clicks]`, segment sizes 1 and 16): start −68.2 / −69.6 / −81.4 dB,
  release −77.6 / −80.0 / −98.0, kill −85.6 / −87.7 / −100.1, gain step −75.0 / −81.4 / −99.4 at
  44.1 / 48 / 96 kHz.

## LFOs

- The triangle is `4·|((φ + 0.75) mod 1) − 0.5| − 1`: 0 at φ = 0, rising (`../NOTES.md`'s first
  formula had the sign reversed).
- Smooth random passes through each held value at the wrap: the first tick after a wrap sits within
  one tick's cosine glide of it.
- **A mono LFO with sync ignores the rate target**: its phase is the song position's, and a rate
  that moved it would leave the grid. Free mono LFOs take the target from instrument sources.
- **A legato hand-over copies the LFOs** (phase, held values, depth, increment) with the envelopes,
  so a modulation runs on across the hand-over. Rejected: restarting them at the new voice's phase,
  an audible jump at every legato note.
- **Random phase at the note-on:** `evaluateNoteOn` (Sample select, Sample start) reads the LFOs at
  their start phase; for a random-phase LFO that is the drawn phase, the one the voice then runs
  from.

## Matrix

- Compiled on the message thread into flat records split by when the target is read: depth slots
  (evaluated first, so a tick's LFO values carry that tick's depth), tick slots, note-on slots and
  the mono LFOs' slots. A voice skips the LFOs no slot reads.
- **Breakpoint curves read unipolar sources on 0…127** (every unipolar source, not only the MIDI
  ones, so one curve editor scale serves them all) and bipolar ones on −1…+1. Rejected: 0…1 for the
  non-MIDI sources, two scales in one editor.

## Cost

`[.perf]` (`taskset -c 4 AgateTests_voice "[.perf]"`): one voice after the player, 48 kHz, the best
of 101 runs of 256 samples (31 before M1b), cycles from `perf_event_open` (user space), on the
reference i9-12900K, pinned to one P-core. Cycles per sample, mono / stereo:

| Row | M1a | M1b |
|---|---|---|
| neutral (the copy path) | 24.8 / 25.5 | 17.4 / 17.6 |
| ENV 1 in its attack (per-sample gains) | 44.5 / 45.1 | 31.0 / 31.4 |
| three envelopes moving, no filter | — | 32.1 / 32.6 |
| one LP 12 | — | 31.3 / 33.0 |
| one LP 24 | — | 36.8 / 37.8 |
| **two LP 24, three envelopes** (the budget's voice) | 63.7 / **79.1** | 46.5 / **47.9**; routed: 62.2 / **64.1** |
| the same, four LFOs, eight slots | 109.6 / 125.2 | 87.5 / 89.4 |
| the same with drive 0.3 | 264.4 / 430.4 | 243.2 / 391.1 |
| LP 24 and the ladder, modulated | 244.7 / 269.2 | 228.7 / 252.4 |
| drive 0.3 alone | 182.6 / 331.9 | 171.4 / 318.5 |

**Void by PLAN's rule, to be re-run:** every figure here was taken under a load average above 2
(M1b 2.98, two runs on cores 2 and 4 agreeing within 2 cycles, the table is core 4; M1a 4.08); the machine's load did
not fall below 2 in the half hour waited (other applications). The M1a rows were taken on the M1a
code before the change; the rows marked — did not exist then. *Routed* (M1b review, load 4.55,
void as well): the budget row with ENV 2 → cutoff 1 and ENV 3 → cutoff 2, as Gate 12's budget voice
(`tests/support/GatePerf.cpp`); before, the row's envelopes moved but reached no filter, so the
cutoffs never changed and the coefficient cache skipped them.

**The budget** (`PLAN.md`, *Performance budget*) **is not met.** The gate is the voice through the
engine (Gate 12, `../NOTES.md`, *Measured in M1b*): 111–113 cycles per sample at r 0.5 and 1.02
(≤ 97.9), 199 at r = 2 (≤ 195.8), 285 at r = 4 (≤ 342.6). *(M2)* 97.9 / 99.0 / 185.2 / 268.2 after
the exact savings below and in the engine (`../NOTES.md`, *Measured in M2*; void, load average 6):
r 1.02 still about 1 % over. The sum of this bench's components, the
player's Standard stereo 23.1 at r ≤ rx (`../../player/NOTES.md`) plus 64.1 here, is 87: it leaves
out what the engine spends per voice besides (its tick, telemetry, the bus sums: 37.3 cycles through
the engine for the player-only voice at the copy path, against 5.3 + 17.6 benched, so about 14;
about 24 for the budget voice). Components and gate are kept apart: this table is for tuning the
voice DSP, Gate 12 for the budget.

**Every M1b change is sound-identical:** a battery of 696 renders (`[.reference]`,
`ReferenceRender.cpp`: every filter kind at three resonances with a moving cutoff, serial and
parallel routing with a modulated blend, drive, a drive switching, gains and the kill fade, a type
change through `remap`, everything at once; 44.1, 48 and 96 kHz, mono and stereo, segments 16 and
7) written before the work and compared after it: 696 of 696 bit-exact. Run it before and after
any refactor here (`AGATE_VOICE_REFERENCE=<file> AGATE_VOICE_REFERENCE_MODE=write|compare`).

- **Fused filters on two lanes.** The SVF section is latency-bound: each sample waits for the last
  sample's two states. The bank now runs both channels in one SSE2 (NEON on arm64) register and
  both slots' sections in one loop, so up to four sections' recursions overlap. Each lane does the
  scalar code's IEEE operations in the scalar order (no FMA, `-ffp-contract=off`), so the bits do
  not move. The output mix is `(m0·x + m1·bp) + m2·lp` with per-kind weights (HP 1, −k, −1; BP 0,
  mix, 0; notch 1, −k, 0; peak 1, mix, 0), which reproduces each kind's own expression to the bit;
  LP returns its state without the mix. The 25 SVF pairs (none, LP 12, LP 24, other 12, other 24
  for each slot) are template instances picked from a table. Rejected: SIMD per slot (32 cycles
  for the two LP 24 sections in a bench, against 24 fused), and the generic mix for LP as well (35).
- **The tick skips what did not change.** `applyControl` keeps the inputs it last turned into
  coefficients (the control's cutoffs, resonances, drive, blend and envelope fields, the sums of
  the voice's 28 targets, the tempo) and returns at once when they are equal; per part, a filter
  slot recomputes only when its clamped cutoff or resonance moved (and then the prewarp only for a
  new cutoff, the resonance term only for a new resonance), the LFO increments only for a new rate
  or tempo, an envelope's times, curves and sustain only when its twelve inputs moved. `start()`
  and `remap()` mark the cache stale. The same inputs give the same coefficients, so this is exact.
  Rejected: advancing the envelopes lazily (fewer `advance` calls, but a different rounding path).
- **The gains' selects in four lanes.** `emitGains` picks per sample between the gain and the
  unmultiplied sample (Gate 1's x·1.0 rule) with SSE2/NEON masks; GCC does not vectorise the select
  itself under `-ftrapping-math`.

*(M2, issue #5)* More of the same, each exact and checked with the battery (696 of 696 bit-exact
after each step); their effect through the engine is in `../NOTES.md`, *Measured in M2* (this
bench's rows do not resolve them: run to run they move by more, at load average 7):

- **The control compare in place.** `ControlInputs::matches()` compares the control's and the sums'
  runs where they lie (`memcmp`), instead of copying them into a temporary first; an envelope's
  twelve inputs likewise (its six control fields, its five times and its sustain among the sums).
- **An SVF section's k** (1/q) is divided again only for a new q: an LP 24's first section never
  changes it, the others only with the resonance.
- **`Segment::advance (n)`** skips the division and the `ceil` when the arrival is further than
  n samples by a margin (10⁻¹²) far above the products' rounding: there the quotient exceeds n
  whatever its rounding, so the result is the one the division gives.
- The LFO's age in seconds is divided only inside the fade-in branch that reads it; `remember()`
  copies a whole tick with a constant-size `memcpy`.
- **The filters read and write floats.** Undriven and with no bank crossfade, `shape()` hands the
  source and `shaped` to `FilterBank::processFloat()`, the fused loop instanced for float in and
  out: each sample is widened as it is read and rounded as it is written, the conversions the
  double path did in two passes of their own. The ladder keeps the double path.

**Not met, and the options.** The four-LFO, eight-slot row is 89 + 23 = 112 cycles: that row is
not the budget's voice, and Gate 12 reports it. Of its 89, about 55 are the tick (amortised over
16 samples): `std::sin` per LFO, `exp2` and the `tan` prewarp per modulated cutoff, the envelopes'
`advance`. Options, each a sound change within about 10⁻⁹: an LFO sine by a polynomial or a
rotating phasor; the prewarp by a table with interpolation. Drive (171–391 cycles) is two ADAA
evaluations per oversampled sample (`logCosh`: `sinh` and `log1p`, or `exp` and `log1p`), per channel: SIMD
polynomial transcendentals across the channels would halve it, changing bits near 10⁻¹². Neither is
done: both change the sound, and the budget row does not need them.
