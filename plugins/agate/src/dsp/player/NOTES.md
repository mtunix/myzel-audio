# Player: interpolation, tiers, position, loops

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The specification of Agate's sample player (`PLAN.md`, *Interpolation*, *Performance budget*,
*Gates* 1–3, 5, 7, 12): the M0 interpolation study and what it measured, the four quality tiers, the
2× source, the play position, the ratio and its modulation, start, end, reverse, loops and release
to end, and the gates with their numbers. The engine that drives the player is `../engine/NOTES.md`;
the frames it reads come from `../stream/NOTES.md`. Product names appear only here and in `PLAN.md`.

Status: **M1 built** (2026-12-03): `Kernels.h/.cpp` (tables and reads), `Lanes.h` (SSE2, NEON and a
scalar reference), `ZonePlayer.h/.cpp` (`SamplePlayer` and `PlayerFactory`), tested by
`AgateTests_player` (*M1 status* at the end). Markers as in `../engine/NOTES.md`:

- **source**: read in the cited document or source file;
- **measured**: run in the M0 session, by the method given, on the prototype named in *Prototype*;
  "measured in M1" is the repo's code under `AgateTests_player`, or the M1 prototype named there.
  Signal measurements in Python 3 / NumPy 1.26.4 driving the C++ kernels (float32 audio path,
  double design) through ctypes; costs in C++ with a hardware cycle counter;
- **Agate's design**: our choice, with the reason;
- **inference**: reasoning or arithmetic, not measured;
- **not verified**: looked for and not found, or not read.

## Sources

| Source | What it gives | Read |
|---|---|---|
| O. Niemitalo, *Polynomial Interpolators for High-Quality Resampling of Oversampled Audio* (2001), `deip.pdf` | optimal 2×-oversampled polynomials (z-form coefficients, sections 6.11 and 6.13), their modified SNR (4-point 4th-order 2×: 69.8 dB; 6-point 5th-order 2×: 111.4 dB), the assumption that the input is oversampled and pre-emphasised, and that interpolating non-oversampled data is outside the comparison | read |
| J. O. Smith, *Digital Audio Resampling Home Page*, pages *Implementation*, *Theory of Operation / Practice*, *Choice of Table Size*, *Choice of Interpolation Resolution*, *Conclusions* (CCRMA) | the time register as fixed point (integer, filter-table index, interpolation fraction); one wing of the filter tabulated with a difference table, linearly interpolated; for downsampling the filter is stretched so its cutoff follows the output, with (2Nz + 1)·max(Fs, Fs′) multiply-adds per second and ⌈Nz·Fs/Fs′⌉ extra input samples | read |
| sfizz `src/sfizz/Interpolators.h`, `Interpolators.hpp`, `WindowedSinc.h` (branch `develop`, repository archived 2026-06-21), BSD-2 | interpolator models nearest, linear, Hermite 3, B-spline 3, windowed sinc 8…72 points; Kaiser β from 6 (8 points) to 10 (72 points), linear in the point count; a 65 536-entry table per size; `process (values, coeff)` takes no ratio, so the sinc's cutoff does not follow the ratio | read, the files named; its offline (freewheel) quality switch **not verified** |
| `common/dsp/Interpolators.h` (`WindowedSinc`, `MirroredRing`), `common/dsp/Oversampler2x.h` (`Oversampler2x`, `LinearPhaseHalfBand<K>`) | a 12-tap sinc at 512 phases with lerp (fixed cutoff); the IIR 2× oversampler (not linear phase); the linear-phase half-band whose `upsample()` copies the input to one phase | read |
| `../stream/NOTES.md`, `../engine/NOTES.md` (written in parallel in M0) | what the player sees (`SampleData`, regions, the view); the tick grid, the pitch sum, the zone fields the player owns | read |
| J. F. Kaiser's window design formulas (A ≈ 14.36·Δf·(N − 1) + 7.95; β = 0.1102·(A − 8.7) for A > 50) | tap counts and β for a target stop band | record only: the standard textbook forms, used for the design rule and checked against measurement below |
| R. Bristow-Johnson, loop splicing (music-dsp list); Fink, Holters & Zölzer, *Signal-matched power-complementary cross-fading*, DAFx 2016 | loop crossfade shapes | record only (`PLAN.md`, *References*); not read in this study |

## Conventions

- **Ratio** `r = 2^(pitch/12) · fileRate / hostRate`: file frames advanced per output sample. An
  output frequency is `f_out = r · f_file` (in Hz, with `f_file` at the file's rate scaled by
  `hostRate/fileRate`); pitch-up is r > 1 (**source**: `PLAN.md`, *Interpolation*).
- **Frames** are file frames everywhere in this file, also for the 2× source (it is stored as two
  planes, *The 2× source*).
- **"Alias-free"** means: every component below the band edge `b = min (20 kHz, 0.4535·hostRate)`
  that is not the signal itself (aliases, images, kernel noise) at least the gate's threshold below
  the signal. Folding about the output's Nyquist puts a component at `f > hostRate/2` at
  `hostRate − f`, so a kernel must stop everything above `hostRate − b`: a transition band of
  20–28 kHz at a 48 kHz host and 20–24.1 kHz at 44.1 kHz (**inference**).
- **Spur** in the tables: the largest spectral component at or below b, outside ±16 bins of the
  fundamental, in dB relative to the input sine (method in *Gates*, Gate 2).
- **Cost** is CPU cycles per output sample per voice on an Intel Core i9-12900K P-core (pinned to
  cpu 9), the minimum of 21–41 runs of 256-sample blocks, read from `perf_event_open`'s cycle
  counter; wall time on this shared machine (load 7–15) was too noisy to rank candidates.
  Converted at 4.7 GHz (the P-core clock the run's cycle and wall figures imply, 4.5–4.9 GHz):
  1 cycle per sample at 48 kHz is 0.00102 % of a core; the 0.1 % budget is 98 cycles
  (**inference**: arithmetic).
- **Builds:** `g++ 13.3 -O2 -march=x86-64-v2 -ffp-contract=off` for the tables below; the repo's
  flags (`-O3`, baseline x86-64, `-ffp-contract=off`, root `CMakeLists.txt`) gave the tier paths'
  cycles within 2 % (**measured**, `bench_final_repo.txt`; the scalar reference kernels differ, unused). The kernels use SSE2 only.

## The study

### Candidates and method

`PLAN.md` named linear; the 4- and 6-point optimal polynomials on the raw source and on a 2× source
made at load; and a polyphase Kaiser sinc of 16 and 32 taps with and without a ratio-scaled cutoff.
All were built (`agate_interp.h`, `simd.h`, `lib.cpp`), plus Hermite 4 (a common baseline), a
33-tap linear-phase pre-emphasis for the polynomials (Niemitalo's assumption; `eq.py`, least squares,
flat to 0.0017 dB for 6p5o with up to +5.85 dB of boost), sinc 8/12/16 on the 2× source, and scaled
sincs of 48 and 64 taps.

Signals (**measured**, `analyse.py`, results in `results_v2.*`): steady sines of amplitude 0.5, one at
0.45·fileRate and a log grid up to it, at −12, 0, +1, +4, +7, +12, +24, +36 st, files at 44.1, 48 and
96 kHz, host 48 kHz. Every non-zero transposition is detuned by +3.7 cents: at exact ratios such as
0.5 a 2× kernel sits at the same few phases for the whole render, behaves as a fixed filter, and
hides its spurs (the first run, `results_v1.*`, showed 2× kernels 20–40 dB better than they are).

### Quality, host 48 kHz (measured)

| Candidate | Worst spur, r ≤ ~1.3 | Worst spur, pitch-up to +36 st | Gain at 20 kHz output (0 st, fraction 0.5) | Bit-exact at r = 1, whole start |
|---|---|---|---|---|
| linear | −10 dB (−12 st) | −1 dB | −8.4 dB | yes |
| Hermite 4 | about as linear | about as linear | | yes |
| 4p4o on 2× | −76 dB | folds (below) | −3.8 dB | **no** |
| 6p5o on 2× | −118.8 dB | folds | −5.8 dB | **no** |
| 6p5o on 2× with the 33-tap pre-emphasis | −113 dB | folds | ±0.0003 dB | **no** |
| sinc 16 / 32, fixed cutoff, raw source | −20 / −29 dB (−12 st: the 0.45·fs sine's image); 44.1→48: −54.8 / −90.5 dB | fold at about 0 dB | | yes |
| sinc 16 / 32 / 48 / 64, scaled, raw source | −20 / −29 / −38 / −46 dB at −12 st (same image) | −45…−58 / −85…−98 / −125…−135 / −135…−143 dB | | yes |
| sinc 8 / 12 / 16 on 2× | −67 / −98 / −132 dB | folds | −0.0036 / −0.0002 / 0.0000 dB | yes |
| linear on 2× | −23 dB | folds | −1.6 dB | yes |

What the table shows (**inference** from it and from the convention above):

- **A kernel whose cutoff does not follow the ratio cannot stop fold-over on pitch-up.** At r > 1,
  file content above `(hostRate − b)/r` lands above the output's Nyquist and folds back at its full
  level, whatever the kernel's quality (sfizz's sinc, the polynomials, the 2× kernels: all fold at
  close to 0 dB at +12 st and above). Only a kernel stretched by r removes it; its cost grows with r
  (N·r taps per output sample), as J. O. Smith states.
- **On the raw source, pitch-down and 44.1→48 need a long kernel:** a sine at 0.45·fileRate has its
  image at 0.55·fileRate, a transition of a tenth of the file's rate. The 2× source moves that
  transition into a 96-tap half-band computed once at load, after which 16 taps at 2× reach the
  float floor.
- **The optimal polynomials** are not interpolating (they do not pass through the samples), so they
  fail Gate 1 without a separate copy path and, with pre-emphasis, a third copy of the audio. Their
  droop needs that pre-emphasis, and at 6p5o they cost more than the 16-tap sinc on 2× (below).
  `PLAN.md`'s Standard candidate is rejected on those three counts.

### Cost (measured, `bench_final_O2.txt`)

Cycles per output sample per voice, kernel only (no loop logic), mono / stereo:

| Kernel | r 0.5 | r 1 (fractional) | r 2 | r 4 |
|---|---|---|---|---|
| copy (r = 1, whole position) | | 0.3 / 0.5 | | |
| linear, and linear on 2× | 3.3 / 4.6 | 3.3 / 4.6 | 3.3 / 4.6 | 3.3 / 4.7 |
| Hermite 4 | 8.3 / 14.8 | | | |
| 4p4o on 2× / 6p5o on 2× | 11.5 / 20.8 · 17.9 / 33.8 | | | |
| sinc 8 / 12 / 16 on 2×, SSE | 9.9 / 15.1 · 11.5 / 17.7 · 13.4 / 20.1 | same | same | same |
| sinc 32 fixed, SSE | 19.7 / 30.3 | | | |
| 2× sinc 16 ≤ rx, scaled 8 above | 13.5 / 20.1 | 13.4 / 20.2 | 45.8 / 53.0 | 81.9 / 94.2 |
| … scaled 16 above | 13.4 / 20.1 | 13.4 / 20.3 | 92.8 / 106.0 | 170.4 / 191.6 |
| … scaled 32 above | 13.5 / 20.2 | 13.4 / 20.3 | 183.5 / 200.8 | 341.4 / 373.3 |
| … scaled 48 above | 13.4 / 20.3 | 13.4 / 20.4 | 262.4 / 286.3 | 508.0 / 551.5 |
| … scaled 64 above | 13.4 / 20.1 | 13.4 / 20.2 | 347.2 / 377.5 | 671.8 / 730.4 |
| … scaled 96 above | 13.4 / 20.1 | 13.4 / 20.2 | 535.1 / 585.0 | 1013.1 / 1116.1 |
| … scaled 128 above | 13.4 / 20.1 | 13.4 / 20.3 | 765.4 / 841.0 | 1401.8 / 1559.8 |

Load-time cost (**measured**, same run): the half-band (96 taps per odd output, float, scalar)
5.9 ns per file frame per channel; the 33-tap pre-emphasis 3.9 ns. One minute of stereo 48 kHz
through the half-band: about 34 ms of one core (**inference**: 2.88 M frames × 2 × 5.9 ns).

## Tiers

**Agate's design**, chosen from the tables above and from the per-host measurements below.

| Tier | r ≤ rx | r > rx | Use |
|---|---|---|---|
| **Draft** | linear on the 2× source | the same (folds on pitch-up) | many voices on a weak machine |
| **Standard** (default) | 16-tap Kaiser sinc on the 2× source | ratio-scaled sinc on the file's own samples, *Standard* column below | playing |
| **High** | the same 2× sinc | ratio-scaled sinc, *High* column | mixing |
| **Render** | the same 2× sinc | ratio-scaled sinc, *Render* column | offline render (`isNonRealtime()`), always |

`rx = max (1, (1 − b/hostRate) / 0.5465)`: up to this ratio the 2× path is alias-free (its images
start at the half-band's stop edge, 0.5465·fileRate, and land above `hostRate − b` while
r·0.5465 ≥ 1 − b/hostRate) (**inference**, confirmed by measurement: −131.8 dB at r ≤ rx). rx is
1.0674 (+1.12 st) at 48 kHz, 1.0 at 44.1 kHz and below, 1.4149 at 88.2 kHz, 1.4486 at 96 kHz.
Every tier plays a sample at its own rate, or pitched down, or up by about a semitone at 48 kHz,
through the same 16 taps, so changing the tier changes nothing there.

**The 2× kernel:** 16 taps at the 2× rate (8 per plane), Kaiser β = 13.75, cutoff at the 2×
source's Nyquist, 1024 phases with linear interpolation between them and a difference table beside
the values (Smith), every phase normalised to a DC gain of 1, so phase 0 is an exact unit impulse.
Passband to 20 kHz: −0.00001…0 dB (**measured**).

**The scaled kernel** (Smith's method, as prototyped in `ScaledSinc` and `ScaledFast`): one wing of a
Kaiser-windowed sinc of N taps (cutoff at the source's Nyquist), tabulated at 1024 points per unit,
value and difference interleaved, with 4·1024 + 2 guard zeros after the wing. For a ratio s =
min (r, 8) the wing is read at a table step of 1024/s per source sample, the sum scaled by 1/s, so
the cutoff falls to the output's Nyquist and about N·s taps are summed. The per-ratio work (step,
limit, gain) is done once per tick (`ScaledFast::prepare`); table positions are 32-bit fixed point
with `30 − ⌈log2 ((N/2 + 4)·1024)⌉` fractional bits, so the wing's end never overflows (15 bits at
48 taps, 14 at 96).

Kernel per host rate (taps, Kaiser β) (**Agate's design**: the fewest taps, a multiple of 8, whose
stop band from `hostRate − b` meets the tier's target, β tuned in `proto_resp.py`; checked by the
Kaiser formula, which predicts 43.9, 120.4, 160 dB at 48 kHz and 49.4, 134.8 dB at 44.1 kHz):

| Host rate | Standard | High | Render |
|---|---|---|---|
| below 46 kHz (44.1, and 32, 22.05 kHz by the relative band edge) | 32, 4.5 | 96, 14.0 | 96, 14.0 (128 taps measured no better: float floor) |
| 46–80 kHz (48, 64 kHz) | 16, 4.0 | 48, 12.5 | 64, 16.75 |
| 80 kHz and above (88.2, 96, 176.4, 192 kHz) | 8, 7.25 | 16, 14.5 | 24, 22.0 |

Tables are built in `prepareToPlay` for the host rate (never on the audio thread) and shared by all
voices. Above r = 8 the stretch stays at 8 (`PLAN.md`'s +3 octaves): the kernel no longer follows the
ratio and fold-over is allowed; Gate 2 stops at r = 8.

Rejected (**Agate's design**, from the study): the optimal polynomials (above); a fixed-cutoff sinc
as the top tier (folds on pitch-up, `PLAN.md` already says why); a scaled sinc on the raw source at
r ≤ 1 (−20 to −46 dB at −12 st for 16–64 taps, against −132 dB for 16 taps on 2×); mip-maps of
the source (another copy per octave; not measured); a 2× source used by the scaled kernel too (it
would need 2N·r taps).

### Per host rate (measured, `tiers.py`, `tiers.txt`, `tiers_render441.txt`, `cap.txt`)

Worst spur over files at 44.1, 48 and 96 kHz and −24, −12, −1, 0, +1, +4, +7, +12, +24, +36 st
(ratios above 8 skipped; the cap rows play the largest transposition with r ≤ 8, detuned down):

| Host | Tier | r ≤ rx (not 1) | r = 1, fractional start | rx < r ≤ 8 | at the cap (r ≈ 7.98 or the largest ≤ 8) |
|---|---|---|---|---|---|
| 48 kHz | Draft | −23.0 | −148.8 | −0.2 (folds) | |
| | Standard | −131.8 | −145.7 | −46.8 | −61.4…−65.2 |
| | High | −131.8 | −145.7 | −127.3 | −132.9…−138.6 |
| | Render | −131.8 | −145.7 | −135.8 | −137.0…−145.7 |
| 44.1 kHz | Draft | −23.0 | −148.8 | −0.2 | |
| | Standard | −131.8 | −145.7 | −54.8 | −54.0…−72.1 |
| | High / Render | −131.8 | −145.7 | −134.2 | −137.0…−146.1 |
| 96 kHz | Draft | −23.0 | −159.3 | −0.4 | |
| | Standard | −131.8 | −146.9 | −75.3 | −77.0…−83.8 |
| | High | −131.8 | −146.9 | −141.9 | −142.2…−148.9 |
| | Render | −131.8 | −146.9 | −147.8 | −148.9…−159.4 |

The −131.8 dB floor of every 2× row is float32 arithmetic (the double design reaches −134 dB in the
half-band alone) (**inference**). A continuous log sweep (`sweep.py`, 20 s, frames of 8192 with hop
2048, Kaiser β 20; `sweep48.txt`) reads lower than the steady sines on pitch-up: Standard −58.9…−70.2,
High −136.1…−140.7, Render −136.5…−152.6, Draft −14.6…−48.7 dB at 48 kHz; the steady sines are the
gate, the sweep is reported.

**Passband** (`passband.py`, `passband48.txt`; host 48 kHz, files 44.1/48/96 kHz, 0 and −12 st, start
fractions 0.25 and 0.5, 60 sines to b): Draft −2.38…0 dB, Standard −0.023…+0.027 dB, High and Render
−0.00001…0 dB. Over every transposition and host rate (`tiers.json`): Draft down to −2.38 dB
(44.1 kHz host), Standard down to −0.034 dB, High and Render −0.0000 dB.

**The path switch at rx** (`switch.py`, host 48 kHz, just above rx, a 40-sine multitone of peak 0.5):
the 2× path and the scaled path differ by at most −45.1 dB (Standard), −70.1 dB (High), −80.0 dB
(Render) relative to the peak; with the multitone kept below 16.8 kHz (outputs below 18 kHz),
−53.0, −126.4, −127.6 dB. The difference is the scaled kernel's response near 20 kHz, so a voice
crossing rx crossfades the two paths (*Ratio and control*).

## The 2× source

- **Filter** (**Agate's design**): a linear-phase half-band, Kaiser-windowed, 96 non-zero taps on
  the odd phase (g_k = sinc (k + ½)·w((k + ½)/48), normalised so the odd phase has DC gain 1),
  β = 14. Response (**measured**, double): passband ±0.000002 dB to 0.4535·fileRate, stop band
  −134 dB from 0.5465·fileRate. It is `LinearPhaseHalfBand<47>` in `common/dsp/Oversampler2x.h`
  with `stopDb = 135.7`, the same window positions (2j − 95)/96. **Measured in M1**
  (`[kernels]`): 135.7 dB gives β = 0.1102·(135.7 − 8.7) = 13.9954, not 14, so the taps differ from
  the prototype's `HalfBand::design (48, 14)` by up to 2.5e-6 (the 1e-12 check M0 planned cannot
  hold); both have a pass band of ±1.7e-6 dB to 0.4535·fileRate and a stop band of −134.1 dB (common)
  and −134.2 dB (prototype) from 0.5465·fileRate. The common filter is kept: it is what the stream
  area builds plane O with (`../stream/HalfBand.cpp`), and every gate below is measured on it.
- **Exactness:** the even outputs are copies of the file's samples, so the file is kept to the bit
  (**source**: the copy in `upsample()`; **measured**: Gate 1 rows below).
- **Storage: two planes** (**Agate's design**), not interleaved frames: plane E is the file itself,
  plane O holds the samples halfway between (O[i] at position i + ½). The 2× kernel reads 8 taps
  from each plane (at an even 2× index 2i: E[i − 3 … i + 4] and O[i − 4 … i + 3]; at an odd one,
  2i + 1: E[i − 3 … i + 4] and O[i − 3 … i + 4]), the scaled kernel and the copy read plane E only,
  so every read is a contiguous run, positions and loop points stay in file frames, and the copy
  path is the same code at every tier. The prototype's `TwoXSinc` splits the 16-tap table by plane.
- **Always built**, for every tier: Draft also reads it, and a tier change must not need a reload.
  Memory is twice the 1× figures in `../stream/NOTES.md` (*Memory*).
- **Load time:** 5.9 ns per frame per channel in the prototype's block version (**measured**). The
  common `LinearPhaseHalfBand::upsample()` runs one sample at a time in double through a ring; the
  stream area computes plane O with a block method of its own (`../stream/HalfBand.cpp`,
  `computeOdd`) and owns its speed. The player's tests build plane O with the same sum (each output
  alone, in double, taps k = 0 … 47 in order), so their planes equal the loader's to the bit.
- **Streaming:** the loader computes plane O for each chunk, primed with 48 file frames before it
  and run 48 past it, so streamed and resident planes are identical (FIR, same arithmetic, same order;
  `../stream/NOTES.md`, *Load* 5).

## The player

### State

Per voice (**Agate's design**, prototyped in `player.h`):

| Field | Type | Meaning |
|---|---|---|
| `pos` | int64, 32.32 fixed point | the play position in file frames |
| `inc`, `incStep`, `incTarget` | int64, 32.32 | the ratio now, its per-sample step this tick, the tick's end value |
| `dir` | ±1 | direction (reverse zones, reverse and alternate loops) |
| `path` | Draft linear 2×, 2× sinc, scaled | chosen per tick |
| `setup` | step, limit, gain | the scaled kernel's per-tick values |
| `looping`, `crossing`, `crossWraps`, `leave` | bool | loop state (*Loops*) |
| latched `ls`, `le`, `X`, `L` | int64 frames, and their 32.32 forms | the loop in force until the next pass |

### Position

**32.32 fixed point in an int64** (**Agate's design**), chosen over a double accumulator:

- Adding integers is exact, so `pos + n·inc` equals n single steps, and a render cannot depend on
  where blocks split (Gate 7). Loop arithmetic (`pos − L`, `2·last − pos`) is exact, and the 2×
  index is `pos·2` exactly.
- Precision (**measured**, `position.py`): over one hour at 48 kHz, a double accumulator drifts up to
  0.53 frames from the exact sum; 32.32 has no accumulation error, only the ratio's quantisation,
  at most 2⁻³³ frames per sample (0.02 frames an hour at r ≈ 1; a relative ratio error of at most
  5.2e-8, 9e-5 cents, in the cases run).
- Range: ±2³¹ frames, 3.1 hours at 192 kHz. Zones beyond that play their first 2³¹ − 2P frames
  (**Agate's design**; such files are not expected).
- The kernels take `intOf (pos) = pos >> 32` and the top bits of the fraction as the phase.

### Ratio and control

- **The engine hands the ratio once per tick** (`../engine/NOTES.md`, *Event timing*): at tick k it
  computes `r_k = 2^(pitch_k/12)·fileRate/hostRate` in double (exp2 once per tick) and the player
  ramps `inc` linearly from `r_{k−1}` to `r_k` across the tick: `incStep = (toPos (r_k) − inc)/16`
  (integer division), and the tick's last sample sets `inc = toPos (r_k)` exactly. A voice starting
  off the grid holds its start ratio until the next tick (`../engine/NOTES.md`, *Off-grid starts*).
  The ramp costs one tick of latency, the same for every block size.
- Ramped against held per tick (**measured**, `pitchmod.py`, 48 kHz, against a per-sample exp2
  reference): sidebands above 2 kHz for a 6 Hz ±50-cent vibrato −158.2 dB ramped, −103.4 dB held;
  a 40 Hz ±1 st LFO −117.1 against −76.9 dB; a 200 Hz ±1 st LFO −85.6 against −62.9 dB. Waveform
  error (rms re the signal) for a bend 0 → +12 st in 50 ms: −62.1 dB ramped, −0.7 dB held. A pitch
  envelope decaying +24 → 0 st in 2 ms reaches only −15.9 dB ramped: a 16-sample grid cannot follow
  a 2 ms exponential, which is the engine's tick, not the player's.
- The ratio is clamped to [2⁻²⁴, 2¹²] only to keep the arithmetic finite (**Agate's design**).
- **Path per tick:** the tick's larger end ratio `max (r_{k−1}, r_k)` decides: Draft always its
  path; otherwise the 2× sinc when it is ≤ rx, else the scaled kernel prepared for that ratio. When
  the path changes between ticks, that tick is rendered on both paths and crossfaded linearly over
  its 16 samples, the new path's weight (n + 1)/16 at sample n (equal gain: the two paths agree to
  −45 dB or better) (**Agate's design**, prototyped in M1, below).
- **Crossing rx under modulation** (M0 review): rx is 1.0 at a 44.1 kHz host and 1.067 at 48 kHz,
  so a vibrato or bend around the root key, or a 48 kHz library in a 44.1 kHz session (r = 1.088 at
  its root), sits on or above the switch. **Hysteresis** (**Agate's design**, kept after the M1
  prototype): a voice that has left the 2× path returns to it only when the tick's larger ratio
  falls below rx·2^(−1/12), so a ±50-cent vibrato crosses once, not twice per cycle.

**The switch and its hysteresis, prototyped in M1** before the rule froze (`m1/player/rx_proto.cpp`
on the M0 kernels, results `rx_A.txt` … `rx_D.txt`; then ported and re-measured in
`AgateTests_player [ratio]`):

| Question | Measured | Taken |
|---|---|---|
| Crossfade shape at one switch (error spectrum against the analytic sine, 4096-sample Kaiser 20 window on the switch, outside ±2 kHz of the tone, 5/15/19.5 kHz sines) | 44.1 kHz Standard: hard −96.4…−113.3, linear −108.2…−118.8, raised cosine −103.9…−116.7 dB; at 48 and 96 kHz and in High and Render the three agree within 0.5 dB, at the level of the path the voice switches to (48 kHz Standard −59.4…−74.0 dB: the scaled path's own) | linear over the tick: never worse, up to 12 dB better than a hard switch |
| Switches per second, ±50 cents at 6 Hz centred on rx, 10 s | 12.0 without hysteresis, 0.1 with (one switch, then the voice stays scaled); ±100 cents 12.0 / 0.1, ±20 cents at 5 Hz 10.0 / 0.1 (44.1 kHz, about r = 1); a bend 0 → +2 → 0 st at 48 kHz: 1.0 either way | hysteresis of one semitone |
| Quality of a voice held on the scaled path at r ≤ rx (Gate 2's measure, file rate = host rate) | 44.1 kHz r 0.944…0.97: Standard −60.8…−61.1, High and Render −134.3 dB (the 2× path −131.8); 48 kHz r 0.97…1.067: Standard −53.4…−55.9, High −124.7…−130.7, Render −134.2…−138.0 dB | inside the r > rx limits of every tier; Gate 2 (steady ratios) never sees it |
| Cost of that voice (kernel only, stereo, cycles per sample) | 44.1 kHz: 2× 21.5, Standard 103.4, High 273.3, Render 272.8; 48 kHz: 21.5, 57.7, 144.4, 184.3 | the budget row *just above rx* (*Performance budget*) covers it |
| The alternative: the 2× path above rx for band-limited samples | on sines up to 0.4535·fileRate the 2× path holds −129.9…−131.6 dB to r = 1.20 (44.1 kHz) and 1.25 (48 kHz); but the committed corpus's largest STFT bin above 0.4535·fileRate (Kaiser 24, 8192) is −61.4 to −117.3 dB, none of the 18 excerpts under −120 dB (`bandedge.txt`) | rejected: almost no recording qualifies, and it adds a load-time measure and a per-sample-data path rule |

In the repo (`[ratio]`, 5 kHz sine, ratio stepped from rx/1.04 to 1.01·rx, error spectrum around the
switch against the voice held on each path): 44.1 kHz Standard held 2× −136.6, held scaled −102.8,
crossing −106.6 dB; 48 kHz Standard −135.0, −65.9, −72.0; 96 kHz Standard −144.7, −105.0, −111.4;
High at every rate within 3 dB of the cleaner path and below −139 dB. The ±50-cent vibrato about rx
switches at most once in 10 s at 44.1 and 48 kHz.
- **Tier changes** apply to notes started after them (`../engine/NOTES.md`, *Global parameters*);
  offline render (`isNonRealtime()`) selects Render for every voice at its next note-on.

### The identity (fast path)

At `inc == 1 << 32` with a whole position (`pos & 0xffffffff == 0`) the player copies plane E
(**Agate's design**). Every kernel is also exact there (phase 0 is a unit impulse; **measured**:
linear, Hermite 4, every sinc, linear on 2× return the file's values at r = 1, `identity.py`), but arithmetic
loses the sign of −0.0 and, under DAZ, flushes denormal inputs: **measured** (`daz.cpp`, FTZ and DAZ
on as `juce::ScopedNoDenormals` sets them): a copied denormal keeps its bits (`0x000116c2`),
`x·1.0f` returns `0x00000000`; `−0.0·1.0f` keeps its sign. So:

- the copy path is required for Gate 1 at every tier;
- anything after the player that multiplies by an exact 1.0 flushes a denormal sample of a 32-bit
  float file; 16- and 24-bit files never decode to denormals (their smallest step, 2⁻²³, is far
  above 2⁻¹²⁶) (**inference**). Stages at their neutral setting skip the multiply, or Gate 1's
  denormal case is limited to the player (*Proposed changes*, 6).

Start offsets are whole frames (`Sample start` modulation rounds), so a note at its root key and the
file's rate stays on the copy path from its first sample. `ZonePlayer::startAt` adds a fraction of a
frame for the measurements (Gates 2, 3 and 5 start at 0.37 or 0.25); the engine never uses it.

### Padding and the read window

A kernel reads up to `4·N + 8` frames either side of `pos` at the cap (half of N taps stretched by
8, plus the SSE group's over-read). **P = 400 frames** each side of every region
(**Agate's design**): it covers the longest kernel of every host rate (96 taps: 392), so a sample
loaded before the host rate is known never needs reloading. Memory: 400 × 4 bytes × 2 sides × 2 planes
per channel per region, 12.8 KB for a stereo region (**inference**). `PLAN.md`'s "8 samples of
padding" is replaced.

The view (`../stream/NOTES.md`, *What the player sees*) must give **contiguous runs of at least
2P + 1 = 801 frames** around the position (both planes); the ring's mirrored guard grows to 1024
frames. At the 48 kHz rates' kernels the widest read is 2·264 + 1 frames, at 96 kHz 2·104 + 1.

### Start, end, fades

- A forward zone starts at `start + offset`; the voice is finished when `pos ≥ end` (or `< start`
  reversed). After that it outputs exact zeros. The kernel reads the file around the position, not
  the trim: within a kernel's reach of `start` or `end` it sees the frames outside the zone (real
  frames, or the zeros past the file's ends) (**Agate's design**: a band-limited trim needs those
  frames; the zone's fades remove the edge).
- `fadeIn` and `fadeOut` (`../engine/NOTES.md`, *Zone*) are raised cosines over that many file
  frames, by position (they scale with the pitch, as the sample does), gain exactly 1 outside them,
  where the gain is skipped, not multiplied.

### Reverse

A reversed zone plays from `end − 1` towards `start` with `dir = −1`; the copy path at r = 1 returns
the file reversed to the bit (**measured**). With a loop, the player runs in the reversed timeline:
positions are mirrored, `p = (start + end − 1) − q`, loop points with them
(`[start + end − le, start + end − ls)`), and the loop logic below runs on q unchanged; kernels are
symmetric, so reading at p is the same as reading a reversed file (**Agate's design**). **Measured in
M1** (`[loops]`): a reversed zone with each loop mode (forward with X = 0 and 700, reverse with 700,
alternate) renders as the forward zone of the reversed file with the mirrored loop, to the bit at
r = 1 and within 1e-6 at r = 0.73 and 2.3 (the tables' phases f and 1 − f round differently).

### Loops

**Loops live in position space** (**Agate's design**): the kernel always reads the file's own
continuous frames; wrapping changes the position, never the data. Modulated loop points need no
precomputed seam, and a loop at a whole period of the material is invisible (**measured**, below).

Loop points are whole frames, `start ≤ ls < le ≤ end`, X the crossfade length,
`0 ≤ X ≤ min (le − ls, ls − start)` (`../engine/NOTES.md`, *Zone*); a reverse loop reads after
`le`, so its X is also at most `end − le`. The player clamps them to the zone and to the resident
region that holds most of the loop, and latches them at note-on and at every pass of the seam;
edits and loop modulation in between wait for the next pass (`setLoop`). Before the voice reaches
either the latched or the new loop (the run-up), a new loop applies at once.

**The pass** (**Agate's design**, M1): a forward seam, and a reverse loop's backward one, is
*decided* at the first sample at or past where its crossfade begins (`le − X`; for X = 0 the seam
itself): whether it wraps (release to end, *Release to end*) and where it lands. A loop changed
since the last pass is taken there:

- its own seam still ahead of the voice (`q < le′ − X′` forward, `q ≥ ls′ + X′` backwards): taken
  at once, and the voice plays on to that seam;
- otherwise this seam lands on it: the wrap jumps from `le` to `ls′` (backwards from `ls` to
  `le′`), crossfaded over `min (X, X′)` frames, both of which are resident, and the new loop is
  latched at the wrap. However far a modulated loop moved, the pass is as seamless as a fixed
  loop's;
- a decision taken late (a start inside the crossfade region, a loop taken on the way) shortens the
  crossfade so it begins at t = 0 where it is decided; in the ordinary case that removes less than
  one step from X;
- at a turn (alternate, and reverse's first turn) the new loop is taken after the turn; if it lies
  beyond the turning point the voice does not turn and plays on into it;
- a loop whose mode changed (an edit, never modulation) is taken at the next pass and the voice
  turns where it is, or jumps into it when it lies past it (the one case that can click);
- a loop shorter than one step wraps or turns as often as needed within the sample (alternate:
  at most 8 turns, then clamped).

Rejected: latching at the wrap and jumping when the moved loop no longer holds the position (a
click every time modulation outruns a pass); keeping the old loop until the new one contains the
position (a loop moved wholly away would never be taken).

| Mode | Movement | Seam |
|---|---|---|
| **forward** | forward to `le`, then `pos −= L` (L = le − ls) whenever `pos ≥ le` | X = 0: a hard switch. X > 0: for `pos ∈ [le − X, le)` the output is `g_out·K(pos) + g_in·K(pos − L)`, t = (pos − (le − X))/X from 0 to 1; at the wrap the output is already `K(pos − L)`, so the switch is seamless |
| **reverse** | forward to `le`, turn at the last loop frame (`pos = 2·(le − 1) − pos`, `dir = −1`), then backwards; `pos += L` whenever `pos < ls` | as forward, mirrored: for `pos ∈ [ls, ls + X)` moving backwards, `g_out·K(pos) + g_in·K(pos + L)` |
| **alternate** | forward to `le − 1`, reflect (`pos = 2·(le − 1) − pos`, `dir = −1`), backwards to `ls`, reflect (`pos = 2·ls − pos`, `dir = +1`) | the turning frames play once (no frame repeats); the output is continuous, its slope reverses; X is ignored |

- **Crossfade shapes** (`loopCrossfadeShape`): `equalGain` (g_in = t, g_out = 1 − t), the default,
  right for a loop whose two sides are correlated (a good loop); `equalPower` (sin, cos of πt/2)
  for uncorrelated material; and `correlated`, the auto-loop's output (`../analysis/NOTES.md`,
  *Auto-loop*: Fink, Holters & Zölzer's eq. 17, g_in = t/√(1 − 2(1 − r)·t(1 − t)), g_out the same
  of 1 − t, matched to the stored correlation r; r = 1 is `equalGain`) (**Agate's design**). The
  gains are computed per sample from the fixed-point position (the correlated pair from a
  1024-point table built when the loop is latched), so they do not depend on blocks.
- **Exactness at r = 1:** at a whole position both terms are copies, so a crossfaded loop at the
  file's rate is computed from exact samples.
- **Loop end near the file end:** the kernel reads up to 4N + 8 frames past `le`; those are the file's
  frames after the loop (or zeros past the file). With X = 0 the output before the wrap is the file
  band-limited around `le`, after it the file around `ls`; the step between them is the loop's own
  mismatch, not band-limited (**inference**). With X > 0 there is no step. *(M1b)* **Measured**
  through the engine (*Gates*, Gate 5): at r ≥ 0.97 the X = 0 seam's step is within 0.99–1.15× that
  of the same loop baked into a file and played without a loop (Bassoon and Trumpet within 0.2 % at
  r ≥ 2.71), inside the 1.5× bound; at r = 0.5 it is 2.6–3.8× the baked step on three of the four
  loops (Bassoon 1.07 vs 0.42, violin 0.70 vs 0.27, viola ensemble 17.1 vs 4.5; Trumpet 1.04×): the
  step lands in one output sample where the baked loop spreads it over the kernel, and a slowed
  output's own sample steps are half as large. This
  is the case the per-voice seam buffer was kept for; built in M2 (*The seam buffer*, below).

**The seam buffer** (**Agate's design**, M2, #4): a wrapping X = 0 seam plays the loop as if it were
baked into the file, to the bit. When `decide()` settles such a seam, the voice copies the joined
frames into a buffer of its own: plane E over `[join − H, join + H)` (the approach side from the
file, the side beyond the seam from the landing point, shifted by the loop length), and plane O
remade for `i ∈ [join − 48, join + 47)` with the loader's half-band sum in the same order
(`halfBandOdd`, the folded taps of `LinearPhaseHalfBand<47>`), so the result is bit-identical to the
plane a baked file would load. H = `clamp (⌈(2·reach + 64)/8⌉·8, 104, 2·P + 64)`. Every read whose
window lies inside the buffer comes from it (both sides of the wrap; the rest of the run reads the
file as before). The decision for an X = 0 seam moves to `le − (reach + 53)` frames before the seam,
so the buffer is built before the first read that needs it; that is the only behavioural change:
a loop edit now needs to arrive that much earlier to be taken at this pass. The buffer is
`2 × 2 × 2H` floats per voice, allocated with the player (never on the audio thread); building it
costs one copy of `4H` frames and `95 × 48` multiply-adds per channel. *(M2 review, Settled 42)* It is
built once per seam: while the join, its shift, H and the side beyond stay the same, a later pass only
re-points the buffer, so a loop of a few periods no longer rebuilds it every pass (the review
measured a one-period loop of 16 frames at 3.7–13× the unlooped file's cycles, against 1.0–1.1× in
M1). Measured after (`AgateTests "[.perf][seams]"`, a one-period loop of 16 and 48 frames, Standard
and High, r 0.5 / 1 / 2.71 / 4.3): 1.15–1.86× the unlooped file, at a load average of 3.7, so the
figures are void under Settled 23 and only the ratio between rows of one run is read. The reads
through the buffer stay per sample; a block path is the next step if Gate 12 needs it. A chunk of
the join that is not readable (a streamed region not yet resident) leaves the buffer off and the
seam plays as before. A wrap that loops more than once in one step, or a moved loop whose landing
changes after the decision, also drops it for that pass. Rejected: no buffer (the step lands in one
output sample: 2.6–3.8× the baked step at r = 0.5); precomputing a baked seam per loop at load
(modulated loops land anywhere, and every edit would rebuild it on the message thread); deciding
X = 0 seams at `le` (the reads before the seam already need the joined frames).
**Measured** (`[loops][seambuffer]`, every tier, r 0.5…7.9, fractional start, 40 passes): the looped
voice equals the loop baked into a file **to the bit**; a loop moved at every pass under a vibrato
equals its passes baked end to end, to the bit. Through the engine (`AgateMeasure seams`, full
grid): every X = 0 row passes at 1.000× the baked step (Bassoon 0.419 against the baked 0.419 at
r = 0.5, was 1.068; violin 0.269, was 0.696; viola ensemble 4.54, was 17.10).

**Measured** (`player_test.cpp`, `player_test.txt`): a cosine of period 96 frames tiled exactly,
loops of five periods, a fractional start (0.37), against the same tier on the unlooped file, at
r = 0.5, 0.97, 1.0, 1.5, 2.71, 4.3, 7.9, Standard and High, host 48 kHz:

| Loop | Largest difference from the unlooped render (re 0.5) |
|---|---|
| forward, X = 0 | 0 (bit-exact) at every ratio |
| forward, X = 240, equal gain | −138.5 dB or less |
| alternate, turning at a peak and a trough | −123.7 dB or less (High, r = 7.9); 0 at r = 0.5 and 1.0 |

**Measured in M1** (`[loops]`, the repo's player, Standard, High and Render, same ratios, 40 000
samples, the alternate loop from a peak to a trough 4.5 periods later): forward X = 0 bit-exact
everywhere; X = 240 equal gain −138.5 dB or less; alternate −123.7 dB or less (High, r = 7.9), 0 at
r = 0.5 and 1. A loop moved every tick by whole periods (position and length, Standard and High,
r = 0.5, 1, 2.71) still renders the unlooped file to the bit with X = 0, and within −130 dB with
X = 240.

### Release to end

With `playToEnd` on (`../engine/NOTES.md`, *Zone*), a release sets `leave` (**Agate's design**):

- **forward:** the voice leaves at its next arrival at `le` and plays on to `end`. If the release
  comes while a crossfade is under way, that crossfade completes its wrap, and the voice leaves at
  the next pass. The decision is taken where a crossfade begins, so no crossfade is cut in half.
- **reverse:** the voice leaves at its next arrival at `ls` (moving backwards) and plays on
  backwards to `start`.
- **alternate:** the voice leaves at its next forward pass of `le − 1` and plays on to `end`.

Without `playToEnd`, the release leaves the player looping; the amp envelope ends the voice.
**Measured** (`player_test.cpp`): released mid-loop at r = 1.5 with X = 1000, the voice made no
further wrap and finished at the zone's end. **Measured in M1** (`[release]`): the same; released
inside a crossfade, one wrap (that crossfade's) and then the end; reverse leaves at `ls` backwards and
finishes below `start`; alternate leaves at its next forward pass and finishes at `end`; without
`playToEnd` the voice still loops 300 000 samples later.

## Gates

What each `PLAN.md` gate checks in the player (run in `AgateTests_player` and
`AgateMeasure`: `aliasing`, `passband`, `seams`, through the engine; the engine and stream add their rows in their NOTES).

| Gate | Player check |
|---|---|
| 1 Identity | at r exactly 1 and a whole start, every tier, mono and stereo, forward and reversed, 44.1/48/96 kHz: output equals plane E to the bit, including a −0.0 sample and a denormal (32-bit float source), with FTZ and DAZ on; zeros after the end. **Measured** in the prototype: Draft, Standard, High, Render and reversed bit-exact (without FTZ/DAZ; the copy is shown to survive DAZ by `daz.cpp`). **M1:** every combination bit-exact with FTZ and DAZ on, at blocks 1, 64 and 517, resident and streaming (a head plus a ring, forward and reversed), with a start offset and a trimmed end |
| 2 Aliasing | signals: steady sines of amplitude 0.5, one at 0.45·fileRate and 24 log-spaced from 20 Hz to 0.45·fileRate, each rendered alone; files at 44.1, 48, 96 kHz; transpositions −24, −12, −1, 0, +1, +4, +7, +12, +24, +36 st, every non-zero one detuned +3.7 cents, those above r = 8 replaced by the largest transposition with r ≤ 8 minus 3.7 cents; start fraction 0.37 (0.25 at r = 1); host 44.1, 48, 96 kHz with that rate's tables. Measure: 1024 samples settle, then 32 768 output samples, Kaiser window β = 24, FFT; the spur is the largest bin at or below b outside ±16 bins of the fundamental, in dB re 0.5. **Thresholds** below. The continuous log sweep is reported |
| 3 Passband | the fundamental's gain (least-squares fit at its exact frequency) for 60 log-spaced sines up to an output of b, at 0 and −12 st, start fractions 0.25 and 0.5, files at 44.1, 48, 96 kHz, every host rate: within the tier's limit below |
| 5 Loop seams, periodic | the periodic-material test above at r = 0.5…7.9 and every tier but Draft: forward X = 0 bit-exact; forward with an equal-gain crossfade ≤ −130 dB; alternate ≤ −115 dB |
| 5 Loop seams, real loops (M1, through the engine) | the committed sustained excerpts `vsco-PSBassoon_A#1_v2_1`, `vsco-LLVln_ArcoVib_G4_f`, `vsco-Sum_SHTrumpet_sus_C3_v3_rr1`, `vsco-ViolaEns_susvib_B2_v2_1` with the rank-0 loops the analysis prototype found (`../analysis/NOTES.md`, *Tests*), forward, at r = 0.5, 0.97, 1, 1.5, 2.71, 4.3, Standard and High; three cases: X = 0, the loop's own crossfade, and the crossfade under modulation (pitch LFO ±1 st at 5 Hz, loop position ±0.1 loop length at 0.3 Hz). Measure: the analysis seam metrics (*step* against the rendered body's 99th percentile, *jump* against its 95th) on the voice's output over three loop passes. **Pass:** with the crossfade, both ratios ≤ 1 in every case; with X = 0, the step ratio at every r within 1.5× the step of the same loop baked into a file (the loop body repeated, played unlooped at the same r and tier: the loop's own mismatch, band-limited). *(M1b)* The bound was 1.5× the ratio at r = 1; the baked Bassoon loop itself, played without a loop, measures 0.750 at r = 2.71 against 0.325 at r = 1 (the metric's window is fixed in output samples, so the body's statistics change with r), so that bound failed every loop at high r for a reason that is not the seam. An X = 0 row outside the bound is what triggers the per-voice seam buffer (*Loops*). *(M2)* The own-crossfade rows' bound is max (1, 1.01× the same loop with its crossfade baked into the file, played unlooped at the same r and tier): the viola ensemble's loop itself measures a jump of 1.0498 at r = 2.71 baked, so ≤ 1 failed it for its seam, not the player's; the player is within 0.0005 of the baked figure on every own-crossfade row. *(2026-12-27, Settled 111)* Under modulation the same bound, against the passes the voice took, baked with each one's landing and crossfade |
| 7 Determinism (player share) | a looped zone with a crossfade under pitch modulation (±7 st at 1.5 Hz plus ±0.3 st at 31 Hz, host 48 kHz): block sizes 1, 7, 64, 512 render identically at every tier. **Measured**: identical in the prototype; **M1**: identical, stereo, a 44.1 kHz file with a fade-in, every tier |
| 12 Perf (player share) | cycles per output sample per voice, stereo, whole player (kernel, loop logic, control), at r = 0.5, 1 (fractional start), 2, 4 and the copy path; gated on the reference machine (below), reported elsewhere |

**Gate 2 thresholds** (worst spur, dB; measured worst in brackets; margins 6–7 dB except Draft):

| Tier | r ≤ rx | rx < r ≤ 8, host 44.1 kHz | host 48 kHz | host 96 kHz |
|---|---|---|---|---|
| Draft | ≤ −20 (−23.0) | reported | reported | reported |
| Standard | ≤ −125 (−131.8) | ≤ −48 (−54.0) | ≤ −40 (−46.8) | ≤ −68 (−75.3) |
| High | ≤ −125 (−131.8) | ≤ −120 (−134.2) | ≤ −120 (−127.3) | ≤ −120 (−141.9) |
| Render | ≤ −125 (−131.8) | ≤ −125 (−134.2) | ≤ −125 (−135.8) | ≤ −125 (−147.8) |

`PLAN.md`'s "High ≤ −100 dB to +24" becomes ≤ −120 dB to the cap.

**Gate 3 limits** (gain to b, dB; measured range in brackets): Draft ≥ −3.0 (−2.38); Standard within
±0.05 (−0.034…+0.027); High and Render within ±0.001 (−0.00001…0).

### Performance budget

The prototype player, mono, whole (control grid, loop with a 2000-frame crossfade, kernel), host
48 kHz (**measured**, `player_bench.cpp`, `player_bench.txt`, cycles per sample):

| Tier | r 0.5 | r 0.97 | r 2 | r 4 |
|---|---|---|---|---|
| Draft | 25.3 | 27.5 | 25.1 | 25.2 |
| Standard | 32.3 | 36.8 | 112.4 | 194.2 |
| High | 32.3 | 37.0 | 288.1 | 524.6 |

About 20 cycles of each row are the prototype's per-sample bookkeeping (Draft's kernel alone is 3.3);
M1 renders runs between the next tick, seam, crossfade start and end with one inner loop per path,
which removed most of it (**measured in M1**, below).

**Measured in M1** (`AgateTests_player "[.perf]"`, the repo's player, **stereo**, whole: ticks of 16,
`beginTick` each, 256-sample blocks, the same loop with a 2000-frame crossfade; user-space cycles from
`perf_event_open`, minimum of 21 × 131 072 samples; i9-12900K pinned to cpu 9, load average 4.7;
repo flags):

| Tier, host 48 kHz | copy | r 0.5 | r 1 (fractional) | r 2 | r 4 |
|---|---|---|---|---|---|
| Draft | 5.1 | 9.3 | 9.7 | 9.7 | 9.9 |
| Standard | 5.3 | 22.6 | 23.0 | 111.0 | 194.2 |
| High | 5.2 | 22.4 | 22.8 | 291.0 | 547.0 |
| Render | 5.2 | 22.5 | 22.9 | 377.9 | 717.0 |

At 44.1 kHz (32 / 96 / 96 scaled taps): Standard 202.5 and 371.1 at r = 2 and 4, High 578.6 and
1095.7, Render 577.6 and 1098.6; at 96 kHz (8 / 16 / 24): Standard 59.8 and 99.9, High 112.0 and
194.9, Render 155.2 and 284.5; r ≤ 1 as at 48 kHz. Just above rx, Standard: 109.4 (r 1.02) and
126.3 (r 1.09) at 44.1 kHz, 79.7 at 48 kHz r 1.09, 23.0 at 48 kHz r 1.02 (still the 2× path). Every
48 kHz row is inside the budget below, the copy path at a sixth of it.

**Budget for the player alone, stereo, gated on the i9-12900K reference (cycles per sample; % of a
core at 48 kHz and 4.7 GHz)** (**Agate's design**, about 1.3× the measured or inferred figure):

| Tier | copy path | r 0.5 and 1 | r 2 | r 4 |
|---|---|---|---|---|
| Draft | ≤ 30 | ≤ 40 (0.04 %) | ≤ 40 | ≤ 40 |
| Standard | ≤ 30 | ≤ 60 (0.06 %) | ≤ 160 (0.16 %) | ≤ 280 (0.29 %) |
| High | ≤ 30 | ≤ 60 | ≤ 400 (0.41 %) | ≤ 750 (0.77 %) |
| Render | reported | reported | reported | reported |

Rows just above rx, where common cases play (M0 review; measured in M1 above: 109.4, 126.3 and
79.7): Standard at r = 1.02 and 1.09 on a 44.1 kHz host (32 scaled taps) ≤ 140 cycles (about
0.14 %); on a 48 kHz host at r = 1.09 (16 taps) ≤ 90. The budget at 44.1 kHz for r = 2 and 4 is not
set: Standard's 32 taps cost 202.5 and 371.1 there (above the 48 kHz rows' 160 and 280). Gate 2 adds the same ratios
(1.02, 1.09 at 44.1 and 48 kHz host) to its grid, with the thresholds of the r > rx column.

The Standard budget in nanoseconds at 4.7 GHz: 12.8 ns at r ≤ 1, 34 ns at r = 2, 60 ns at r = 4. The copy path's 30 cycles is the prototype's bookkeeping; the copy itself is 0.5. `PLAN.md`'s
voice budget (Standard voice with two filters and three envelopes ≤ 0.1 % of a core) holds at
r ≤ rx with ≤ 0.06 % for the player; at r = 2 the Standard player alone is about 0.11 %, at r = 4
about 0.2 % (**inference** from the measured rows), so the voice budget is stated per ratio
(*Proposed changes*, 4). Other machines: the gate compares cycles, with a clean reference run as the
baseline; CI runners report only.

## Prototype

In the M0 session's scratchpad,
`/tmp/claude-1000/-home-mtunix-Documents-myzel-audio/84f54b6e-1425-4f32-bc76-3e99e0ec8e66/scratchpad/agate/interp/`
(cleared on reboot; this file is written so M1 can rebuild without it):

| File | What M1 takes from it |
|---|---|
| `src/agate_interp.h` | `Pos`, `toPos`, `intOf`, `fracBitsOf`; `kaiser`, `sinc`, `besselI0`; `SincTable` (polyphase, per-phase DC normalisation, value and difference tables); `ScaledSinc` (wing design, guards, the scalar reference); `HalfBand` (design, block `upsample`); the polynomial kernels (study only) |
| `src/simd.h` | `hsum` (lane order equal to the scalar sum, bit-identical results); `sincSse`, `sincSse2`; `ScaledFast` (`build`, `prepare`, `run<stereo>`): the kernel to port |
| `src/player.h` | `Source` (two planes, padding), `TwoXSinc` (the 16-tap table split by plane), `Kernels::prepare` (the per-host-rate table), `Player` (position, tick ramp, fast path, loops, crossfade, release to end) |
| `src/player_test.cpp`, `player_test.txt` | identity, determinism, loop seams, release to end: 24 checks, all pass |
| `src/player_bench.cpp`, `player_bench.txt`; `src/bench.cpp`, `bench_final_O2.txt`, `bench_final_repo.txt` | the cost tables |
| `src/lib.cpp`, `py/common.py` | the ctypes bridge for the measurement scripts |
| `py/analyse.py`, `py/tiers.py`, `py/cap.py`, `py/passband.py`, `py/sweep.py`, `py/switch.py`, `py/identity.py`, `py/position.py`, `py/pitchmod.py`, `py/eq.py`, `py/proto_resp.py` | the measurements; `tiers.py` and `passband.py` are Gate 2 and 3 as `AgateMeasure aliasing` and `passband` run them |
| `src/daz.cpp` | the DAZ check |
| `dl/` | the downloaded sources (Niemitalo's paper, Smith's pages, the sfizz files) |

Not in the prototype: the path-switch crossfade, reverse zones with loops, fades, stereo through
`Player`, the engine's absolute tick grid (the prototype counts ticks from note-on; neither depends
on block boundaries). All of them are in the M1 code and its tests.

**M1** (2026-12-03), in the repo and the M1 scratchpad (`…/scratchpad/agate/m1/player/`):

| File | What it holds |
|---|---|
| `Kernels.h`, `Kernels.cpp` | the design functions; `TwoXTable` (16 taps, 1024 phases, split by plane); `ScaledKernel` (wing, guards, fixed-point `prepare`, `reach`); `scaledDesign` and `switchRatioFor` per host rate; `KernelSet` (one host rate's tables, rx and its return ratio, the equal-power table); the three reads `readLinear2x`, `readTwoX`, `readScaled`, templated on the lanes |
| `Lanes.h` | four float and four int32 lanes: SSE2, NEON, and `ScalarLanes`, the same IEEE operations in the same order, so the native reads equal the scalar ones bit for bit (`[kernels]`) |
| `ZonePlayer.h`, `ZonePlayer.cpp` | `ZonePlayer` (`SamplePlayer`): the timeline, the tick ramp, the path rule with its crossfade and hysteresis, loops and passes, fades, release to end, the stream duties (`keep`, rate, `framesAhead`, `starved`); `ZonePlayerFactory` and `makePlayerFactory()` |
| `m1/player/rx_proto.cpp`, `rx_*.txt`, `bandedge.py`, `bandedge.txt` | the rx switch prototype (*Ratio and control*) and the corpus's content above the band edge |

## M1 test plan

`AgateTests_player`:

| Tag | Tests |
|---|---|
| `[position]` | 32.32 arithmetic: n steps equal one multiply; loop wrap and reflection exact; ratio clamp |
| `[kernels]` | the 2× table's phase 0 is a unit impulse; SSE equals scalar bit for bit (2× sinc); the scaled kernel within 6e-7 of its double design; `LinearPhaseHalfBand<47>(135.7)` equals the prototype's half-band; per-host-rate table selection |
| `[identity]` | Gate 1's player rows, with FTZ and DAZ on |
| `[alias]`, `[passband]` | Gates 2 and 3 on a reduced grid (48 kHz host, 8 sines; the r = 1.02 and 1.09 rows at 44.1 and 48 kHz); the full grid under `[.slow]` (`[alias-full]`, `[passband-full]`, 51 s) and in `AgateMeasure aliasing` and `passband` |
| `[loops]` | the periodic-material seams; latch at the pass; crossfade bounds; reverse zones with each loop mode; alternate turning frames played once |
| `[release]` | play to end in each mode; release inside a crossfade |
| `[stream]` | the trailing edge and the rate per tick; frames ahead counting down; starved and zeros at the ring's end; a reversed zone streaming downwards to the bit; a loop in resident frames never running out |
| `[ratio]` | tick ramp ends exactly on target; off-grid start holds; path switch crossfade at rx; stretch held at 8 above the cap |
| `[determinism]` | Gate 7's player row |
| `[.perf]` | Gate 12's player rows |

## Not verified

- sfizz's offline (freewheel) quality switch, which `PLAN.md` cites for Render.
- The speed of `common/dsp/Oversampler2x.h`'s `LinearPhaseHalfBand::upsample()` on a whole file
  (the stream area's block method replaces it).
- Host rates other than 44.1, 48 and 96 kHz (the band rule predicts 88.2 kHz Standard at −62.8 dB
  and High at −125.6 dB by the Kaiser formula; not run).
- Cycle counts on other CPUs, the NEON lanes (compiled only where NEON exists; not built here) and
  MSVC builds.
- The equal-power and correlated loop crossfades on real loops (their gains are checked at the
  midpoint on a constant file, `[loops]`; the periodic rows use equal gain).
- Bristow-Johnson's and Fink, Holters & Zölzer's crossfade work (not read).

## M1 status

Built and tested 2026-12-03 (`AgateTests_player`: 36 test cases and 639 assertions in the default run, all pass, 4.6 s;
`[.slow]` and `[.perf]` as above). Measured in M1 on the repo's code:

- **Gate 1:** bit-exact at every tier, mono and stereo, forward and reversed, 44.1/48/96 kHz, with
  FTZ and DAZ, resident and streaming; −0.0 and denormals kept.
- **Gate 2** (full grid, `[alias-full]`): worst spur at r ≤ rx −131.8 dB for every tier but Draft
  (−23.0) at all three host rates; at r = 1 with a fractional start −152.4 (Draft −154.3); above rx
  Standard −54.0 / −45.6 / −75.3 dB, High −134.2 / −127.3 / −141.9, Render −134.2 / −135.8 / −147.8 at
  44.1 / 48 / 96 kHz (the 48 kHz Standard row's worst is the added r = 1.09 row; without it −46.8 as
  in M0). Every threshold holds.
- **Gate 3** (`[passband-full]`): Draft −2.38 dB (−2.01 at 96 kHz), Standard −0.023…+0.027 dB, High
  and Render −0.00001…0 dB.
- **Gate 5, periodic:** forward X = 0 bit-exact, X = 240 ≤ −138.5 dB, alternate ≤ −123.7 dB; moved
  loops seamless (*Loops*).
- **Gate 5 through the engine** (*(M1b)*, `AgateMeasure seams`, host 44.1 kHz, Standard and High;
  the quick grid in `AgateTests "[gates][seams]"`): periodic material at r 0.5…7.9 within every
  bound, X = 0 bit-exact at every tier. Real loops: at r = 1 the engine's metrics equal the analysis
  prototype's (Bassoon step 0.325 vs 0.319, jump 0.899 vs 0.899). With X = 0 the step is within the
  baked-loop bound at r ≥ 0.97 and **fails at r = 0.5** on three of four loops (*Loops*,
  *Loop end near the file end*). With the loops' own crossfade 90 of 92 gated rows pass; the viola
  ensemble's jump is 1.050 at r = 2.71 (**fails**). Under modulation (pitch ±1 st at 5 Hz, loop
  position ±0.1 at 0.3 Hz) 16 of 92 gated rows **failed** at 1.0004–1.169 (Bassoon r 0.97 step
  1.168 the worst): moving the loop lands its ends on unmatched points, and a vibrato spreads the
  body's own statistics. *(M1b review)* The position LFO started at phase 0, so the first seams saw
  almost no movement, and loop length was not modulated, though the engine NOTES name it; now LFO 2
  (position) and LFO 3 (length ×2^±0.1 at 0.2 Hz) start at a quarter cycle, at full depth: **4 of 92
  fail** at 1.031–1.035 (the trumpet's jump at r 0.5, the viola's at r 4.3), the rest pass. These
  rows run in their own case in the default tests (`Options::seamSet`, so neither case renders the
  other's rows); its reduced grid (r 0.97, 1, 2.71, loops under 20 000 samples) holds none of the four,
  so it gates, and the full grid (`AgateMeasure seams`) shows them (#4); the jump is not measurable on the trumpet's loop above r = 2 (fewer
  than four body frames between seams). The periodic rows check that the looped voice ends inside
  its loop (the engine's telemetry), so a loop that never engaged cannot pass as identical.
- **Gate 7:** identical at blocks 1, 7, 64, 512, every tier.
- **Gate 12:** the table in *Performance budget*; every 48 kHz row inside its budget.
- **Kernels:** the native lanes equal `ScalarLanes` bit for bit on 2× and scaled reads; the scaled
  kernel is within 3.1e-7…4.5e-7 of its double-precision design (signal ±0.5; MSVC on CI 4.84e-7,
  so the test bound is 6e-7; M0's 2.4e-7 compared SSE with a float scalar version, not with the
  design); P = 400 covers every kernel's reach at the
  cap; rx per host rate as *Tiers* states (88.2 kHz: 1.4149, M0 wrote 1.4147).

## M2 status

The seam buffer (*Loops*, #4), 2026-12-18 (`AgateTests_player`: 38 test cases, 743 assertions, all
pass, 4.6 s; `[.slow]` both pass). Measured through the engine (`AgateMeasure seams`, full grid,
host 44.1 kHz): **291 pass, 4 fail** (was 283 and 12). Released: the six X = 0 rows at r = 0.5
(the seam buffer: each now equals the baked step, *Loops*) and the viola ensemble's two
own-crossfade jump rows at r = 2.71 (1.0497 against the faded passes' 1.0498: the loop's own seam;
bound now max (1, 1.01× faded), *Gates*). Still failing, the same four modulated rows as M1
(Settled 32): the trumpet's jump at r 0.5 (1.0348, Standard and High) and the viola ensemble's at
r 4.3 (1.0311, 1.0329). They are not the player's: with one modulation at a time the trumpet
passes under the vibrato alone (0.909) and fails with the loop moved (position alone 1.077, length
alone 1.072, both 1.176), so its moved passes land on seams the analysis did not choose; the viola
fails under the vibrato alone (1.017: two seams against the 95th percentile of a body whose pitch
moves) and passes with the loop moved (0.89–0.94). The player plays moved passes as their passes
baked end to end, to the bit (`[seambuffer]`, X = 0), and own crossfades within 0.0005 of the
baked figure. The reduced grid CI gates (`AgateTests "[gates][seams]"`) holds none of the four and
passes (40 pass). Unchanged: Gate 1 identity (`AgateMeasure identity`, 1242 rows bit-exact),
Gates 2 and 3 (`[.slow]` full grids pass), Gate 7 (`determinism`, 164 rows) and the goldens
(error −339 dB against the recorded files, so nothing was re-recorded).

## M5 status

Gate 12 (#5), 2026-12-19, the sound unchanged. Two cuts, both in the 2× and scaled reads:

- **Both channels' sums at once.** `Lanes::sum2` adds the two accumulators' lanes with shuffles in
  the same pairs and order as `sum` (`(v0 + v1) + (v2 + v3)`), so each channel's bits are `sum`'s;
  `readTwoX` and `readScaled` call it for stereo. The scalar sum's store and reload were about 17 %
  of the 2× path's instructions (callgrind). NEON uses `vpaddq_f32` on aarch64, else the scalar pair.
- **`toPos` without `llround`.** `x − trunc (x)` is exact for |x| < 2⁶³, so the rounding (half away
  from zero) is two comparisons; a test checks it against `llround` on ties, their neighbours and
  600 000 random values (`[ratio]`).

Bit-exact: the voice battery against the base build's reference file, `AgateMeasure` identity,
aliasing, passband, clicks, seams, flex and determinism with the same values as the base (the goldens
−339 dB, identical) and the 44 click dumps byte-identical. The cycles are `../engine/NOTES.md`,
*Measured in M5*.

Gate 5's four modulated rows stay as *M2 status* left them: no player fix. One more figure: the own
crossfade baked into the file and played under the same modulation (the vibrato moves it; the loop
targets have no loop there to move) measures 0.909 on the trumpet at r 0.5 against the player's
1.0348, and 1.0173 / 1.0159 on the viola at r 4.3 against 1.0311 / 1.0329. Settled 46's bound
max (1, 1.01× that) releases none of the four (1, 1.0275, 1.0261); tried and not kept. The trumpet's
rows measure seams the moved loop lands on, which the analysis did not choose; the viola's, a
vibrato body's 95th percentile against two seams. Neither is the player's (`PLAN.md`, proposed).

*(2026-12-25)* The unmoved loop baked was the wrong reference for the moved passes; the next section has
the right one.

## The four modulated rows

Measured 2026-12-25 for #4 with a temporary harness (host 44.1 kHz; the engine's own wraps logged and
rebuilt offline in double precision). The player is unchanged; Settled 107 had the options.

*(2026-12-27, Settled 111)* **The gate now bakes these passes itself** (`tests/support/GateSeams.cpp`: `LoggingPlayer`, `bake`) and bounds the
modulated rows by them, max (1, 1.01×). It reads what the table below does: the trumpet 1.0348 against 1.0348, −87.2 dB apart; the viola 1.0311 against 1.0312, −81.2 dB, and
High 1.0329 against 1.0330. Over the full grid the player stays within 0.0001 of the baked jump, −56.9 dB apart or closer (`AgateMeasure seams` reports it per
row). The crossfade has to begin where the voice met it, between two frames, on the loop asked for as the last render ended: half a frame off read −45 dB.

**The player adds nothing.** Every pass baked end to end, each with the landing and the crossfade the voice
took, played without a loop under the same vibrato:

| Row | Player | The same passes baked | Outputs differ by |
|---|---|---|---|
| trumpet, r 0.5, Standard and High | 1.0348 | 1.0348 | −87.2 dB re the peak |
| viola ensemble, r 4.3, Standard | 1.0311 | 1.0312 | −81.2 dB |
| viola ensemble, r 4.3, High | 1.0329 | 1.0330 | −81.1 dB |

**The jump does not measure the seam here.** It divides the worst of a few seams by the 95th percentile of
the note's own spectral changes, so ordinary changes exceed 1 now and then:

- The recording with no loop, under the same vibrato, read at places spaced like the seams (two at a time,
  192 readings per loop and ratio): 13–31 % over 1, the worst 1.025–1.151. At the trumpet's gated phase 10.5 %
  of three-seam readings exceed the player's 1.0348.
- The four rows are one starting phase of the modulation. Over 16 phases (Standard) the player exceeds 1 in
  0–69 % of runs, by loop and ratio. The bassoon at r 1 passes the gate at 0.80 and exceeds 1 at 11 of the 16.
- Better seams don't read better: the trumpet's landings moved to points correlated 0.99 read 1.066.

| Jump over 16 phases, share over 1 | bassoon r 1 / 2.71 | violin r 1 / 2.71 | trumpet r 0.5 / 1 | viola r 2.71 / 4.3 |
|---|---|---|---|---|
| player | 69 / 44 % | 6 / 0 % | 50 / 31 % | 12 / 38 % |
| gains matched to each landing | 62 / 44 % | 6 / 0 % | 38 / 31 % | 19 / 31 % |
| crossfade 1.5× as long | 31 / 44 % | 19 / 0 % | 38 / 38 % | 19 / 31 % |
| both | 31 / 31 % | 19 / 0 % | 31 / 19 % | 19 / 38 % |
| the loop unmoved, vibrato only | 0 / 50 % | 0 / 0 % | 0 / 0 % | 25 / 75 % |
| no loop at all | 19 / 31 % | 14 / 23 % | 13 / 30 % | 24 / 14 % |

No crossfade passes them all. A crossfade 1.5× as long passes all four rows at the gated phase (0.965, 0.993,
0.997), and at those ratios exceeds 1 at 38 and 31 % of the 16 phases, so choosing it would fit the player to one draw. The viola's 1.031 is above the
worst no-loop reading at that ratio (1.025), so its margin is not shown to be chance; the baked passes read the same.

**What is the player's to improve:** a moved loop keeps the correlation stored for the seam the analysis
chose (trumpet 0.994), while its landings correlate at −0.10…0.26. The gains then dip: the crossfade's middle third
sits a median 1.4–3.5 dB under its two sides by loop and ratio, −10 dB at the worst; matched to the landing,
it is within 0.11 dB in the median, −4.5 dB at the worst. The jump hardly sees it. Matching the gains means a correlation
over up to X frames where the seam is decided, on the audio thread, or an equal-power shape for moved loops: a
sound change to modulated loops only. It releases the trumpet's rows (0.983), not the viola's (1.017, 1.020).

## Proposed changes to PLAN.md

Applied in the M0 integration (2026-12-02); items 7 and 8 are made in `../stream/NOTES.md` and
`../engine/NOTES.md`.

1. ***Interpolation*, table:** Draft = linear on the 2× source; Standard = 16-tap Kaiser sinc on the
   2× source up to rx, ratio-scaled Kaiser sinc on the file's samples above (16 taps at 48 kHz, 32 at
   44.1, 8 at 96); High = the same with 48 / 96 / 16 taps; Render = 64 / 96 / 24 taps, used whenever
   the host renders offline. The optimal polynomials are dropped (not interpolating, so no Gate 1
   without a copy; droop needing pre-emphasis; slower than the 16-tap sinc on 2×). The 2× source is
   built for every tier (memory × 2 always).
2. ***Interpolation*, padding sentence:** replace "8 samples of padding … wraps into the loop at the
   seam" by: P = 400 frames of padding; loops wrap in position space (the kernel reads the file's
   own frames; forward and reverse loops crossfade by a dual read, alternate loops reflect); the
   ratio's kernel stretch is capped at 8.
3. ***Gates* 2 and 3:** the signals, detune, cap rows and thresholds of this file's *Gates*: High
   ≤ −120 dB to r = 8 (not −100 dB to +24), Standard ≤ −125 dB to rx and ≤ −40 dB above at 48 kHz,
   Draft ≤ −20 dB to rx; passband Draft ≥ −3 dB, Standard ±0.05 dB, High and Render ±0.001 dB.
4. ***Performance budget*:** the player's per-tier budget table above (cycles on the reference
   machine, stereo, r = 0.5, 1, 2, 4); the 0.1 % voice budget applies at r ≤ rx, with 0.2 % at r = 2
   and 0.35 % at r = 4 for a Standard voice with two filters and three envelopes.
5. ***Gates* 12:** gated in cycles on the reference machine (i9-12900K), reported on CI.
6. ***Gates* 1:** the player's copy path is part of the gate; a stage at its neutral setting must skip
   its multiply, not multiply by 1.0, or a denormal in a 32-bit float file is flushed under DAZ
   (measured). `../engine/NOTES.md` (*Conventions*, "multiplies by exactly 1.0f") needs the same.
7. **For `../stream/NOTES.md`** (*What the player sees*): the 2× source as two planes in file frames
   (`Region` gains a second pointer per channel for plane O; `frames` and positions stay file
   frames); P = 400, not ≤ 32; contiguous view windows of ≥ 801 frames (ring guard 1024); the loop's
   resident region covers `[ls − X − P, le + P)`.
8. **For `../engine/NOTES.md`:** the ratio ramp is from the previous tick's value to this tick's
   (one tick of latency); `loopCrossfadeShape` is `equalGain` (default) or `equalPower`; play to end
   in reverse loops leaves at `ls` backwards; zone fades are by position.
9. ***References*:** add J. O. Smith's resampling pages as read (Implementation, Theory, Table Size,
   Interpolation Resolution, Conclusions); sfizz `Interpolators.hpp` and `WindowedSinc.h` as read.
