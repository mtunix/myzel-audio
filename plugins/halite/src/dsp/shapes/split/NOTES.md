# Split: the band filter

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records are in `MEASURED.md` beside this file; each section moved there keeps a stub
heading here.

**Steep (M2b, 2026-11-14)**, Settled 38: a cut of two steep shelves that holds the full depth across
the band and next to none a third of an octave past it (*The edges*), for the Ess band and the Harsh
band. It replaces M2's magnitude-matched 2nd-order bell (*History*). The design comes from an offline study (Python
reference, scripts not committed: `split2_ref.py`, `vectors2.py`, `realised.py`), ported and checked
against its vectors; its modulation is not the study's, which clicked in the chain (*Modulation*).
Numbers marked *measured* come from `HaliteTests_reduction "[split]"`, `"[accuracy]"`, `"[clicks]"`,
`"[.report]"` and `"[.perf]"`, at 48 kHz unless stated.

## The interface

`SplitFilter` is everything the chain knows about Split; the Harsh bell is the same class on the
Harsh prototype.

- `SplitFilter (splitDesign::ess())` or `(splitDesign::harsh())`: the prototype, built for the top
  of its band's Range (24 and 12 dB, `Shapes.h`; the processor asserts they equal `Parameters.h`).
  A deeper depth is held there.
- `setBand (kind, low, high)`: a **bell**, the full depth over [low, high] and back to next to none a
  third of an octave past either edge (*The edges*), or a **high shelf** from low, the band the detector measures
  (`Detector::bandsFor`). `SplitFilter::kindFor` is the chain's rule: a shelf once the upper Detect
  handle reaches 0.4 · fs; a change between bell and shelf is a lane change (crossfaded).
- `process (x, removed, channels, depths, paths, n, phase, limit)`: **what the band removes**,
  `x − filtered (x)`, for one or two signals, with one depth for both (Linked: one design) or one
  each (Unlinked). Depth = 1 − the linear gain of the cut, a value every sample, with
  `lookahead (phase, n, limit)` more of them after the last sample. Within a segment the depth moves
  as the chain's does, continuous in value and slope (ReductionTrack's quadratic B-spline of hop
  values): the segment's end slope is read from its last two samples. A depth that steps there is
  taken as a step, not a slope (*A step is not a slope*), so any depth on any sample stays stable;
  only the chain's spline gets the click-free path. Depth 0 returns exactly 0 (a branch, not
  arithmetic), so the identity gate does not depend on the filter's state.
- `reset()`: state to zero, the band set last without a glide, the design at depth 0.

## The design (`SplitDesign.{h,cpp}`)

### The prototype

A **shelf** is `|H|² = (B − (1 − G) A) / (B − (1 − 1/G) A)` in `t = Ω² = (fc / f)²`, G the linear
gain: `A (t)` and `B (t)` are the squared numerator and denominator of an elliptic analog low-pass
(passband edge Ω = 1, stopband edge a third of an octave on, 2^(1/3)), i.e. `(1 + G ρ) / (1 + ρ / G)`
with `ρ = |H_LP|² / (1 − |H_LP|²)`. A **bell** over [low, high] is the cut shelf at `low` times a
boost shelf (1/G) at `high · 2^(1/3)`: the cut shelf holds its full depth from `low` up, the boost
shelf gives it back from a third of an octave past `high`, and each stays within 0.1 dB of none a
third of an octave on the other side (the analog prototype; the digital cut: *The edges*).

| | order | passband ripple | stopband | sections (bell) |
|---|---|---|---|---|
| Ess | 6 | 0.0026270336 dB | 28.3164228963 dB: 0.1 dB a third of an octave out at 24 dB | 6 SVFs |
| Harsh | 5 | 0.0100176110 dB | 22.0649609154 dB: the same at 12 dB | 4 SVFs, 2 one-poles |

The poles, zeros and gain are scipy's `signal.ellipap (order, rp, rs)` (1.11.4), embedded; the
polynomials are built from them. A bell is exact at DC (the two shelves' levels cancel); a shelf alone
keeps the even-order prototype's floor there, −0.1 dB at 24 dB (within the collateral gate).

**The edges** (the study, *Options* 2 below for the user): the full depth from Detect Low to Detect
High (in the band at 24 dB −23.86 … −24.00 dB; *measured* at 8 dB −7.98 … −7.99 dB). A third of an
octave past either edge the **analog** cut is within 0.1 dB of none at every depth, and exactly 0.1 dB
at the deepest (24 dB; Harsh 12): the stopband was chosen for it, so it has no margin there. The
**digital** cut, *measured* on the near-Nyquist grids (every band, every FFT bin from a third of an
octave past the edges to 0.45 · fs): within 0.066 dB up to 16 dB of cut at every rate; at 24 dB, 0.100
from 88.2 kHz, but **−0.146 dB at 44.1 kHz** (19052 Hz, Detect 5345 … 15119 Hz) and **−0.190 dB at
48 kHz** (21384 Hz, 6000 … 16971 Hz), where the boost shelf's first-order base no longer follows the
analog shelf near 0.45 · fs (as in the near-Nyquist gate's worst case). The Harsh bell sits on its
analog 0.100 dB at 12 dB, every rate. So the collateral gate holds to 16 dB of Range everywhere, and
misses at the deepest cuts for a band in the top octave at 44.1 and 48 kHz, by up to 0.09 dB near
0.45 · fs, accepted as measured (Settled 43; `"[split]"`: held to 0.2 dB there). The transition lies in the
third of an octave past each edge, where neither gate measures. M2 put the half-depth points at the
edges instead.

### The base

Per edge, a first-order base in `x = sin² (π f / fs)`: `t = α / γ` with `α = (1 − x) + a1 x`,
`γ = c1 x`; `a1 = p (u)`, `c1 = q (u) / (π u)²`, `u = fc / fs`. p and q come from a minimax table of 69
nodes (u = i / 128, node 0 the u → 0 limit; the study's Nelder–Mead fit of the composed cut at the
deepest depth, per prototype), read by Catmull-Rom and clamped to its ends (u ≤ 0.53). A bell's
boost corner goes past that: Detect High stays under 0.4 fs, but `Detector::bandsFor` widens a narrow
band to a third of an octave, up to 0.45 fs, so the corner reaches 0.45 fs × 2^(1/3) = 0.567 fs (equal
handles of 19049 Hz at 48 kHz: 0.561 fs). Past u = 0.53, a1 and q are held at the last node while c1
still scales as 1 / u²; the near-Nyquist gate's grids hold such bands and pass. p and q depend on u
only: no fit per band, nothing to fit on the audio thread.

### The roots

The roots `t_j` of `B − (1 − G) A` at −24 … +24 dB (Harsh ±12) in 1 dB rows, a negative depth giving
the denominator's: one per conjugate pair (above the real axis), then the real root of an odd order.
They are followed from the depth-0 roots `−p²` by Newton continuation in 1/32 dB steps, once, when a
prototype is first used (not on the audio thread: the filter holds a reference), so each section
pairs a numerator root with the denominator root it starts from and is the identity at depth 0. At a
depth the rows are interpolated linearly (the study: within 0.0005 dB). *Measured*: every row is a
root to 10⁻¹³ of the polynomial's scale, and five rows per prototype match the study's within 10⁻¹⁰.

### Sections

Each root gives `|1 − w x|²` with `w = (1 − a1) + t c1`: a conjugate pair is one TPT SVF with M2's
formula from `P = (|1 − w_n|², −|w_n|² / 4)` and `Q` likewise from the denominator's root (its square
roots are non-negative for any w: |1 − w|, |w| and 1 form a triangle); a real root is a TPT one-pole,
`g = (1 − w_d)^(−1/2)`, `r = 1 − √((1 − w_n) / (1 − w_d))`. The cut shelf runs first, so the
intermediate signal never exceeds the input; the boost shelf swaps numerator and denominator roots.
A shelf alone carries the prototype's level, `√(lead (G) / lead (1/G))`; a bell 1.

## Modulation

### The design grid: one design pair per hop, a C1 path between

- **The design runs once per segment of 32 samples**, for the segment's last sample, and once more
  for the sample before it: their difference is the **slope**, the design's change per sample (of the
  depth and of a band on its glide). The coefficients (a1, a2, a3, r0, r1 per section, and the gain)
  follow the **cubic Hermite** from where they are, with the slope they had, to the new design with its
  slope, as forward differences (three additions per coefficient and sample); the segment's last sample
  runs its design exactly. The path is continuous in value and slope, so a fast depth does not click.
- **Segments lie on the hop grid of the reductions each sample reads**, so a segment never crosses a
  hop: the chain knows every depth of a segment once it knows its first (`../NOTES.md`, *Timing*:
  Normal has hop h's value when the hop's first sample leaves the delay, Live reads the newest complete
  hop), renders the depths to the segment's end (`SplitFilter::lookahead`), and the grid adds no lag.
  After a transport restart the audio in flight keeps the previous analysis's grid and its last segment
  ends at the restart (`DesignGrid`; a segment never reads a depth the new analysis has not decided):
  the frame in flight is the uninterrupted render bit for bit up to its last look-ahead, as M2's.
- **Why not the study's linear ramps** (a design every 16 samples, the coefficients in a straight
  line to it): the path's slope steps every segment, which the click gate's 3rd difference sees on the
  330 Hz sines, where a steep cut's phase below its band is not small (the removed part of the sine is
  29 dB under it at 8 dB). *Measured* in the chain: Live, Split, Detect automated every block −49.1 dB
  and Harsh on and off −58.2 dB (Split and Wide; gate −60). On the filter alone, a 330 Hz sine, crest
  in dB (a probe, scratch, not committed):

  | Coefficient path | Live jumps 0 ↔ 8 dB | Live jumps 0 ↔ 24 dB | a random depth every hop | a detector-like ess |
  |---|---|---|---|---|
  | a design every sample | −75.1 | −57.4 | −61.5 | −78.8 |
  | linear ramps every 4 / 8 / 16 samples | −62.0 / −57.4 / −54.8 | −34.5 / −31.8 / −27.9 | −38.5 / −33.5 / −28.7 | −75.2 / −73.3 / −70.9 |
  | quadratic B-spline through the designs, every 16 (lags 8 samples) | −46.5 | −42.6 | −68.5 | −78.8 |
  | Hermite, slopes from the designs before, every 16 | −67.7 | −52.7 | −54.1 | −77.5 |
  | **Hermite, the design's change over the last sample, every 32 (built)** | **−75.4** | **−59.6** | **−63.8** | **−78.8** |

  The built path clicks no more than a design every sample. (A depth that jumps 24 dB within a hop
  clicks even then: the cut itself moves that fast; the chain's Range 8 click scenarios read −76 dB.)
- **Deviation from a design every sample** (`"Split: ringing and modulation, report"`, the removed
  signal on the tests' ess, the chain's spline of hop depths, RMS / peak in dB): a detector-like ess
  (12 dB, 40 ms release) −81.1 / −64.5; Range moving every 512-sample block −75.3 / −61.2; a random
  depth every hop (0 … 24 dB) −40.9 / −33.3; a 24 dB step −55.4 / −30.8. (The study's linear ramps
  every 16: −60, −63, −33, −58 dB RMS.)
- **Cost:** two designs per hop while the depth or the band moves (none while both hold still), about
  75 ns each; the Hermite's three additions per coefficient and sample. One design serves both channels
  in Linked; Unlinked has a path per channel. The kernel runs a segment section by section, so a
  section's coefficients and state stay in registers, and the two signals run in the two lanes of one
  SIMD register (`juce::dsp::SIMDRegister<double>`: SSE2, NEON; a plain pair where JUCE has none), each
  coefficient holding its path's value per lane, so the two cubics step together too. One signal runs
  the same arithmetic in one lane, so the result is the sample-by-sample cascade's bit for bit whatever
  the number of signals; it is latency-bound (*CPU*).

### A step is not a slope

The end slope is the design's change over a segment's last sample, times the segment's length in the
cubic. On the chain's spline that change is at most 63/64 of the deepest depth over 32 samples; a depth
that steps between those two samples (or is noise within a segment) would read as a slope 32 times the
step, and the cubic overshot into unstable coefficients: a step to 24 dB on a segment's last sample
removed 604 times the input's peak, a random depth every sample 10⁹ times (the M2b review's probes,
reproduced). So a change over the last sample larger than the deepest depth over a segment's length
(`SplitFilter::steepestStep`) counts as a step: the segment ends level in depth (the band's glide keeps
its slope). With that, a step on a segment's last sample removes at most 0.70 of the input's peak, a
random depth every sample 0.86, every section's frozen spectral radius under 0.981 (*measured*,
`"[split]"`). On the chain's depths it never acts: the output is the same bit for bit (the golden renders
and a scratch run of the spline of random and 0 ↔ 24 dB hops against the filter without it), and the
cubic test runs on the chain's steepest spline.

### A new band

The edges (log2 Hz of the cut shelf's corner and the boost shelf's) glide in a straight line over
5 ms from where they are; a band that moves again sets off from where the edges are then (M2's fit cost
deferred changes to the end of each glide; a table lookup costs nothing). The design at a segment's end
and the slope see the glide; a glide's start or end is a corner in the band's path, as in M2.

### Ringing

Steep edges ring (the study; no gate measures it; *Options* 3). *Measured*, the removed impulse's energy
60 dB down: the default band 2.94 / 2.98 / 3.10 / 3.56 ms at 4 / 8 / 12 / 24 dB (M2's bell 0.23 ms
at 8 dB); 1.5 … 3 kHz 9.02 … 10.54 ms (M2 0.92 … 1.19); the shelf from 8 kHz 1.71 … 2.10 ms; the Harsh
band (3.2 kHz, 1 octave) 5.06 … 5.46 ms, (1.5 kHz, 0.3 octave) 9.44 … 9.90 ms.

## Measured (M2b, 2026-11-14)

Moved to `MEASURED.md` (*Measured (M2b, 2026-11-14)*): the figures as measured. Read it for a past
number, or before changing what it measured.

## Not verified

- No listening, no DAW: the ringing (3–10 ms) and the transient energy below the band (*Real
  material*) are measured, not heard.
- The CPU figures on any other machine; the golden renders on Windows and macOS (compiled with other
  compilers' rounding; the gate is −60 dB of what each removes, so rounding passes). The two-lane
  kernel was run with SSE2 (the build), AVX2 and JUCE's no-SIMD fallback here, each bit for bit the
  scalar cascade's; not run with NEON (macOS, arm64) or MSVC, which CI builds.
- The base table's provenance: the minimax fit was run in the study (scripts not committed); its result
  is checked by the near-Nyquist gate on every band of the grids, not refitted here.

## History: M2's matched bell

M2 (2026-11-14) built a 2nd-order bell, its half-depth points at the edges (RBJ's peaking EQ), as
`(1 + G ρ) / (1 + ρ / G)` with a 4-number digital shape fitted once per band (equation-error least
squares towards minimax, 2.4 µs, at most once per 5 ms while the band moved) and every depth in closed
form on one TPT SVF, designed every sample the depth moved. Near Nyquist it held 0.29 dB at any rate;
its shape failed the accuracy gate (a band-wide ess came down by 72–79 % of the depth in dB: +0.93 dB
over at 6 dB over, +4.76 at 18) and collateral (−0.19 dB at 1 kHz, −2.54 dB a third of an octave out
at 8 dB), which Settled 38 answered with this cut. CPU then: Split 0.343 %, the worst case 0.421 %.

## Options (for the user)

Settled 41–43 (after M2b, taken on the user's behalf) took 1, 2, 4 and 5: the own-band reading and
the edges as built, both collateral readings accepted as measured (real material reported, not
gated). 3, the ringing, goes to the listening pass (`PLAN.md`, *Open* 3).

1. **Settled 39's reading for Split** (applied in M2b): accuracy is the band's own power losing the
   reduction (−0.00 … −0.08 dB on every test row, 100 % of real events); the landing on B is reported
   (−0.53 … +0.08 dB on the test rows, +1.22 at 24 dB; Speed Auto's overshoot where it misses). Read as
   written, Split fails where Wide does (3 and 6 dB over, by 0.01–0.03 dB), and its rates check at
   176.4/192 kHz.
2. **The edges**: the full depth over Detect Low … High and the transition in the third of an octave
   past them (M2: half the depth at the edges). The collateral gate reads from that third of an octave
   on, so the cut acts where it does not look.
3. **Ringing**: 3–3.6 ms on the default band, about 10 ms on a 1.5 … 3 kHz band (M2: 0.2–1.2 ms):
   for listening in M3.
4. **Collateral on real material: fail** as written (every event within 0.1 dB): within 0.1 dB on 99.3 %
   (VCTK) and 100 % (VocalSet) of esses and 98.7 / 94.3 % of Harsh episodes, the outliers in near-empty
   third octaves (transients of the moving cut). Accept as measured, gate the synthetic reading only, or
   weigh the reading by level.
5. **Collateral at the deepest cuts near Nyquist: fail** as written: −0.146 / −0.190 dB a third of an
   octave above a top-octave band at 44.1 / 48 kHz and 24 dB (*The edges*). Accept it (within 0.1 dB to
   16 dB of Range everywhere), or redesign the prototypes with margin there (not studied: the base's
   near-Nyquist error, 0.05–0.09 dB, is most of the excess, and a prototype alone does not remove it).
