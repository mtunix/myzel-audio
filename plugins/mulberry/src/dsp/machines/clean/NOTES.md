# Clean: ideal memory

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

A delay line that does nothing to the sound until it has to: exact repeats, a chorus as its
wobble, a soft ceiling for the dub runaway, the one machine that lets you choose how Time
changes, and the one that can play its echoes backwards.

| File | Contents |
|---|---|
| `CleanMachine.{h,cpp}` | the machine: reads, record stage (`Limiter`), Glide, Reverse, Wobble |
| `common/dsp/Oversampler2x.h` | `LinearPhaseHalfBand`: the limiter's 8x interpolators and decimators (shared) |
| `common/dsp/Interpolators.h` (repository root) | the windowed-sinc fractional read (shared by every machine) |
| `tests/machines/clean/` | the gates (`support/GateCases.h`) and Clean's own checks |

## Topology

```
rec ─► (+ noise) ─► memory (per line), as recorded
rec ─► 8x linear-phase: residual tanh(x) - x ─► added to that sample 39 samples later (ceiling 3.0)
memory ─► reads at fraction · T(t) + offset (12-tap windowed sinc) ─► feedback buses ─► loop (chain)
  (feedback reads only where the limiting has arrived)
memory ─► the same reads ─┬─ cos(Bπ/2) ──────────────────────────────┐
                          └─ [Reverse: windows of fraction · T] sin(Bπ/2) ─┴─► output buses
```

- **Reads.** 12-tap Kaiser-windowed sinc (beta 8), 512 tabulated fractions, linear between
  them. Every fraction's kernel has the same DC gain and the table carries one scale so that no
  kernel exceeds unity at any frequency (the raw kernels overshoot 0.0013 dB near Nyquist). A
  moving read therefore never modulates the level, and the loop at 100 % can never grow. The
  price is a uniform 0.0013 dB per pass, which `predictedPassGain()` reports. Measured over
  every fraction at 48 kHz: worst loss 0.003 dB to 10 kHz, 0.14 dB at 16 kHz (gate: 0.1 / 0.5).
  Cubic Lagrange would lose 3.3 dB at 16 kHz per pass at half a sample.
  The first per-fraction normalisation (scale only where a kernel overshot) gave each fraction
  a slightly different DC gain: a gliding read then ran through fractions at a few hundred Hz
  and modulated the level by 0.3 %, a -31 dB click crest on the glide gate. One scale fixed it.
- **Record stage.** A tanh scaled to a ceiling of 3.0 (+9.5 dBFS at the record level):
  -0.3 dB at 0 dBFS, inaudible below. The sample goes into memory exactly as recorded; its
  limiting, the residual `clip(x) - x`, is computed at 8x and added to that sample afterwards.
  The 8x path is linear-phase (Kaiser half-band FIRs, K = 14 / 8 / 4, 90–95 dB stop band, one
  extra 8x sample of delay), so its delay is exactly 39 host samples at every frequency and the
  residual lands on the sample it belongs to. The loop's linear part therefore stays exact
  (nothing filters the recorded signal; only the distortion, a fraction of a percent at playing
  level, passes the half-bands) and it limits cleanly when driven. Feedback reads wait until the residual has arrived: they read at least 46
  samples back, so below 46 samples plus the diffuser's 3.7 ms the loop is a little longer than
  Time (outputs read anywhere). The residual's pass band ends near 0.4 fs; a safety ceiling of
  5.0 bounds what it cannot reach (a runaway in the top band only, never at playing level).
  - The first record stage (host rate, Padé approximant with first-order ADAA on the residual)
    aliased at −27 dBc at Drive max: at +24 dB the stage is a hard limiter, its square wave's
    5th, 7th, 9th … harmonics fold at 44.1 kHz. An IIR-oversampled clip would have fixed that
    but put its phase (+3 samples of group delay at 16 kHz per pass) into every repeat; a
    linear-phase path on the written sample would have delayed it by 39 samples, too long
    for Time's 1 ms. Adding the residual after the fact keeps both. tanh replaces the Padé
    approximant because the approximant's clamp (a corner in its second derivative) left
    harmonics that still folded at 8x.
- **Time.** Each line's time has a glided part (Cerulean Echo's inertial transport: 200 ms pull,
  30 ms acceleration, at most 0.5 samples per sample) and a jumped part. Glide (Param A) splits
  every change: (1 - Glide) of it jumps by crossfading two read positions over 40 ms, the rest
  glides. Crossfade gains are equal power with smoothstep easing, so neither end has a kink.
- **Reverse** (Param B, 0 … 1, 0 = off). Below.
- **Wobble.** A read-position chorus: 0.75 sine + 0.25 smooth random at 0.8 Hz × Wobble Rate,
  peak pitch deviation 0.1 % at nominal Wobble (depth = deviation · fs / (2π f)). One transport
  for both lines; in Dual the right line's own LFO blends in over 100 ms.
- **Noise.** White, -100 dBFS RMS at Noise 50 % (a converter's floor), recorded with the signal.

## Reverse

Param B blends every output read with its reversed twin at equal power: forward × cos(Bπ/2) +
reversed × sin(Bπ/2). Only the output buses reverse. The feedback buses keep the forward reads,
so the loop (its gain, echo times, Feedback above 100 %, the limiter, `predictedPassGain`) is the
forward one at every B, and each repeat is the forward loop's repeat played backwards: the
energy steps by Feedback² per repeat, as forward. Every plan read is a feedback tap or an
output, never both (the tap plan reads the feedback at offset 0 and the outputs at their own
offsets; `TapPlanTests` holds it over every mode, Groove, Feel, step count, pan rule and Swell,
also across a weight ramp), so a windowed read is an output read only: no feedback offset and
no feedback floor.

- **Windows.** A read reverses over its own delay: window W = fraction · Time of its line
  (Dual's right line its own Time; each Pattern step, Groove and Feel offset its own fraction).
  Reads at the same fraction share one window. Within a window the read delay is
  offset + 2 (t − start) + fraction · wobble: it runs backwards one sample per sample with no
  resampling, from the newest sample at the window's start to 2 W back at its end, so a note in
  one window plays backwards over the next, its attack arriving at the window's end. Wobble moves
  the reversed read as it moves the forward one.
- **Seams.** At every window end the next window starts and the old read runs on past its end
  for the seam: min(20 ms, W/2), smoothstep-eased equal-power gains (a polynomial quarter sine,
  exact at both ends). The second read exists only during a seam. A seam starts only once the
  new read has left the sinc's minimum delay (6 samples), where its position would otherwise turn
  round; a seam always runs to its end before the window can change again.
- **The seam law is equal power, so a steady tone's level swings in the seam.** The old and new
  reads are 2 W apart; on a tone they are correlated, so their sum depends on the tone's phase
  over 2 W: in phase it rises to +3 dB mid-seam, against it it dips. Measured at W 300 ms, 10 ms
  RMS against the steady level (`"[reverse]"`, sweep of 2 W f = 198 … 202.2): +2.7 dB at whole
  cycles, −7.5 dB at a half cycle, ±0.2 dB a quarter cycle off; on music (uncorrelated across
  2 W) the law keeps the level. Kept: an equal-gain law would dip 3 dB on everything else, and
  the swing lasts the 20 ms of the seam. The test's limits are +3.2 / −9 dB.
- **Latching.** A window's length is taken at its start; a Time change (jump or glide, either
  line, a plan change) takes effect at the next boundary. A read never moves mid-window.
- **Sync.** With SYNC on and the host transport playing with a position and a tempo (the
  processor passes the grid valid flag, the ppq at the block's first sample and the tempo), a
  window of L beats starts where ppq is a whole multiple of L. Windows are anchored in beats:
  each sub-block recomputes a window's end from the current ppq and tempo, so a tempo change
  moves the end with the beat and never moves the read. A transport start, a jump or a loop (a
  position more than one sample off where the last block predicted it) re-aligns each window
  through a seam as soon as no seam runs; a jump that lands the grid's window start where the
  window already started (a loop over whole windows) keeps the window, with no seam (bit-equal
  to no jump within 1e-6). A tempo that slows enough to stretch a window past the memory's
  reach (`longestWindow`) re-aligns it through a seam at its length in samples, instead of
  capping it, which would end it off the grid. Without a usable grid (SYNC off, stopped, no
  position, a position or tempo that is not finite, a tempo outside the synced notes' 20 … 999
  BPM: `usableGrid`, checked by the processor, the chain and the machine) the windows run free
  from the slot's start, at multiples of W. A mono output runs the chain in chunks of the
  prepared block; each chunk gets the grid at its own first sample.
- **B.** B glides per sample (critically damped, 8 ms with 2 ms acceleration, at most 1 per
  10 ms): no step, no slope kink, so neither its start nor its end clicks. At 0, not moving, the
  machine runs the forward code path unchanged: no window is kept and no reversed read happens
  (bit-identical to the forward machine). At exactly 1 the forward share of an output-only read is
  not read at all. Turning B up from 0 starts fresh windows on the grid or the free run. B maps
  through `character::reverse`, which snaps below 0.5 % to 0 and above 99.5 % to 1, where the
  read-out says Off and Reverse (B 0.4 % renders bit-equal to 0, 99.6 % to 1); the echo map uses
  the same mapping.
- **Two lines on one transport** (every mode but Dual's two transports) with the same reads and
  windows read both lines' memories at one delay with `MirroredRing::readPair`: one clamp and one
  kernel for both, each value bit-identical to two `read()`s. Line 1 then keeps line 0's windows
  (`mirrored`). The bus sums add line 0 then line 1 per read, so where a line has several
  outputs (Single with Groove, Pattern) the float sum order differs from line-by-line by
  rounding (≤ 5e-7); B 0 is untouched.
- **Hold** captures the wet output, so with B up the held loop is the reversed sound you hear.
- **Limits.** A window is at least 1 ms (Pattern's shortest steps at 1 ms Time would otherwise
  reverse over a few samples) and at most about 6.4 s at 48 kHz: a reversed read reaches back
  2 W plus a seam, and the 13 s memory holds 12.8 s of that (Groove's fraction 2 at 4 s Time
  would need 16 s). A read with a negative offset (Feel earlier) starts inside the minimum
  delay; the seam waits at zero gain until the window's earliest read has left it.

## Measured (48 kHz unless noted; `MulberryMeasure clean`)

| Gate | Result |
|---|---|
| First echo vs Time, 44.1–192 kHz, 80 / 375 / 1000 ms (and 1–3000 ms in the tests) | ≤ 0.008 samples |
| Per-repeat loss vs prediction, 125 Hz – 8 kHz, 8 repeats | 0.000 dB |
| Per-repeat loss across 44.1 / 48 / 96 / 192 kHz | 0.000 dB |
| Echo level over Drive −12 … +24 dB (−40 dBFS) | 0.006 dB spread |
| AES6 weighted flutter: Wobble 0 / nominal | 0.000 % / 0.047 % |
| 300 → 450 ms jump, 3rd-difference crest (Glide 0 / 0.5 / 1) | −78.7 / −77.8 / −73.4 dB |
| 7 kHz at −1 dBFS, 44.1 kHz, worst alias: Drive 0 / Drive max | −130 dBc / −106 dBc |
| THD at 1 kHz, Drive 0: −24 / −12 / −6 / 0 dBFS | 0.004 / 0.058 / 0.23 / 0.90 % |
| 120 %, Drive max, 0 dBFS square, 60 s | peak +1.7 dBFS (dry + wet), finite |
| Runaway from a click at 120 % | at the ceiling within 2.5 s; peak change 6–8 → 8–10 s 0.49 dB |
| Pulling back to 90 % | −69 dB after 20 s |
| Hold 60 s: octave-band drift / seam crest | 0.000 dB / −88 dB |
| CPU, Single / Pattern 16 steps (added), Reverse off | 1.51 % (budget 2 %; the limiter is 1 %) / +1.00 % (budget +1.5 %) |
| CPU, Single / Pattern 16 steps (added), Reverse 100 % / 50 % | 1.53 / 1.63 % / +1.03 / +1.48 % (part way both shares are read; Pattern's allowance there is +2 %, PLAN.md Performance budget) |

CPU is the best of three runs at load average below 0.8 (each run the best of five, 10 s of
audio). `MulberryMeasure clean` and the `[.perf]` test measure B 0.5, Reverse's dearest setting,
where a single measurement of Pattern's added cost reads +1.48 … +1.71 %, within the +2 %
allowance for Reverse part way (PLAN.md, Performance budget).

Reverse (`MulberryTests_clean "[reverse]"`):

| Gate | Result |
|---|---|
| Off is the forward machine: 17 renders (3 rates, 4 modes, Time changes under Glide 0 / 0.5 / 1, runaway, Hold) | bit-identical |
| Every repeat reversed (5 repeats, 375 / 1000 ms, 44.1 / 48 / 96 kHz): energy step vs Feedback² (limit 0.1 dB) | ≤ 0.026 dB |
| Loudest point of each repeat vs its reversed attack (limit 3 ms) | ≤ 1.7 ms |
| Loop gain at 100 %, B 1 vs B 0 (limit 0.01 dB/s) | −0.0561 vs −0.0564 dB/s (500 ms), equal (1000 ms) |
| 3rd-difference crest, 330 Hz (limit −60 dB): forward / B 1 / B 0.5 / Time 300 → 450 ms at B 1 / B 0 → 1 → 0 | −78.7 / −75.8 / −75.7 / −75.8 / −73.6 dB |
| 1 ms Time at B 1, Single and Pattern 16 (limit −30 dB) | −38.4 dB, finite |
| Window ends vs the host grid (limit 1 sample): steady / after a jump / re-aligned one seam after a jump / free running | 0.0001 / 0.0001 / 0.0001 / 0 samples |
| Host loop of 4 beats (whole windows) vs no jump / a 0.37-beat jump | identical / moves within the seam, crest −75.8 dB |
| Tempo 120 → 100 BPM at B 1, SYNC: window ends vs the beat / crest | 0.01 samples / −75.7 dB |
| Tempo 60 → 30 BPM under a 4-beat window (past the memory): reversed attack vs due / energy elsewhere / crest | 0.6 ms early (limit 3 ms) / −300 dB / −74.7 dB |
| Seam level swing, 10 ms RMS, W 300 ms, 2 W f = 198 … 202.2 (limits +3.2 / −9 dB) | +2.7 / −7.5 dB |
| Host grid with NaN ppq, infinite or 0 BPM | finite, bit-equal to free running |
| B 0.4 % / 99.6 % vs 0 / 1 | bit-equal |
| Processor, mono output in chunks of 64 / a broken host position / 1000 BPM | on the beat / free running / free running (each within 1 sample) |
| Hold 60 s at B 1: octave-band drift / seam crest | 0.000 dB / −86.3 dB (steady −85.3) |
| Dual and Ping-Pong at B 1 | reversed on both sides, finite |
| Off after B has been up (2 s later) | bit-equal to never turned up |

**A 1 ms window seams over 0.5 ms.** At Time 1 ms a reversed read runs for 48 samples and
crossfades over 24: the seam's own curvature reads about −38 dB on the 3rd-difference measure
(its peak sits where the new read leaves the minimum delay), against near 0 dB for a step.

**B 0.5 on a tone with a whole number of cycles in Time cancels.** 330 Hz fits 300 ms in 99
cycles, and the forward and reversed shares of the steady tone nearly cancel (RMS 0.008), so the
crest, relative to that residue, read 13 dB worse (−62.4 dB). The seam gate at B 0.5 uses 307 ms,
where the tone leaves a level to measure the crest against; the cancellation itself is the blend
working (the reversed share of a steady tone is the same tone), not a click.

**A flat loop's runaway keeps filling in.** With no loss anywhere, the click's energy hits the
ceiling in 2.5 s and the peak level is steady from then on, but the waveform keeps densifying:
the RMS still rises 7.8 dB between 6–8 s and 8–10 s and settles after about 25 s, as a
square-like wall. The runaway gate checks the peak.

## References

- T. Laakso et al., *Splitting the Unit Delay*, IEEE SPM 1996: windowed-sinc fractional delay.
- J. F. Kaiser, *Nonrecursive Digital Filter Design Using the I0-sinh Window Function*, 1974:
  the half-band FIRs.
- J. Dattorro, *Effect Design Part 2*, JAES 1997: modulated reads, chorus depth vs rate.
