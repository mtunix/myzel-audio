# Clip: curves, ADAA, oversampling, safety clip

The clip is Galena's whole sound (`PLAN.md`, *Modes*, *Signal flow*, *Latency*, *Gates*): four
memoryless curves at the oversampled rate, antialiased, resampled, DC-blocked in Warm, then a
safety clip at the Ceiling. This file is M0's specification of that path: the curves and their
antiderivatives, which antialiasing runs at which factor and why, the oversampler and its exact
settings, the latency per Filter, how far the resampled signal overshoots the Ceiling and what the
safety clip then does, the aliasing that sets the gate, the DC blocker, Delta, Ceiling
automation, CPU, a survey of open-source clippers, and the changes this asks of `PLAN.md`.

Status: M0 specification, built in M1 (*As built (M1)*, at the end: the files, what deviates, and
the figures measured with the product code, marked **measured (product)**); Input added after M3
(*Input: the effective Ceiling*); the final-stage study after it (*Final stages against the safety
clip*, #52). Marks:

- **measured (study)**: run in M0 through the study tool (*Measured in M0: the study*): JUCE 9.0.5's
  `dsp::Oversampling<float>` (the product's class), the curves in double, the chain in 512-sample
  blocks unless stated, `-O3 -ffp-contract=off`, x86-64 Linux, 48 kHz unless stated;
- **derived**: closed form, checked numerically where stated;
- **Galena's design**: a choice made here where no source decides it;
- **source**: read in the cited paper, page or file; **not verified**: looked for and not read.

## Summary

| Topic | Recommendation | Key figures (measured unless marked) |
|---|---|---|
| Curves | PLAN's, unchanged; its table is right | Soft peak at the Ceiling −1.160 dB, Smooth −1.804 dB, knee ends +3.52 dB, +4.86 dB |
| Antialiasing | **Off: the bare curve. 2×: first-order ADAA after an 8-tap droop pre-filter C8. 4× and up: second-order ADAA after the 5-tap pre-filter C5** | Off bit-identical when idle; passband ±0.0072 dB (2×), ±0.0019 (4×), ±0.0001 (8×–32×); worst aliasing before the safety clip, Hard, 48 kHz: −35.5 (2×), −80.3 (4×), −101.5 (8×), −114.0 dBc (16×) |
| Oversampler | **JUCE `dsp::Oversampling<float>`, stages added one by one with Galena's specifications** (not the constructor's); **since #47 Linear runs Galena's own equiripple half-band FIRs at JUCE's lengths** (*Linear's own stages*) | Linear: ±0.0001 dB to 20 kHz, ≥ 109.3 dB rejection at every factor with JUCE's taps, 116.1 dB with Galena's, the same delay; Minimum: ≥ 115.2 dB. The constructor's max-quality settings measure ±0.08–0.12 dB and −40.8 dB at 44.1 kHz |
| Latency | Linear **94** samples at 44.1/48 kHz, 93 at 88.2/96, 91 at 176.4/192; Minimum **7** at every rate | 1.958 ms Linear, 0.146 ms Minimum at 48 kHz |
| Safety clip | Keep it (Settled 5) but **gate aliasing before it** and report what it adds; the PLAN's "a little aliasing" is not what it measures | Overshoot after ↓OS up to +2.3 dB (Linear) and +4.6 dB (Minimum) on sines, +4.5 / +9.0 dB on white noise; with the clip, Hard at +12 dB measures −20.7 dBc at every factor from 2× (Linear, 48 kHz) |
| Final stage (#52, study) | The user's choice for #48: **a margin under the Ceiling for the oversampled stage** (Linear 2–3 dB, Minimum 4.5 dB) or **a true-peak look-ahead limiter** (BS.1770-5 Annex 2 reading, H = 32, 50 ms release) before the safety clip; recommended the limiter, on level and true peak (it also answers #51); polyBLAMP rejected | Gate / far from 4×: margins −62.3 … −97.7 dBc at 4×, the limiter −59.9 … −61.1 (44.1 kHz) but −26.4 … −32.6 at 48 kHz gate, −65.8 … −72.0 far (the clip: −17.4 … −30.2); level −1.1 … −3.1 dB (margins), −0.14 … −1.06 dB (limiter); limiter +38 samples, BS.1770 true peak ≤ +0.005 dB as measured |
| Aliasing gate | Before the safety clip, per mode and factor (*Aliasing*, table) | Hard: Off −6, 2× −26, 4× −67, 8× −95, 16× −111, 32× −108 dBc; the other modes tighter. As built since #47: 16× and 32× −114 dBc for every mode (*Aliasing*, *The stop-band floor*) |
| DC blocker | First-order TPT high-pass at 5 Hz (`myzel::dsp::DcBlocker`), Warm only; a second one on the Delta path | −0.263 dB, +14.0° at 20 Hz; Warm's DC ≤ −34.4 dB re Ceiling on sines; its tilt of clipped bass takes Warm up to +2.54 dB past the Ceiling before the safety clip (20 Hz sine, +24 dB) |
| Delta | L − y in the oversampled domain (the scheme's own linear part), down-sampled by a resampler of its own, DC-blocked in Warm, plus the safety residue | Exactly 0 below the knee; Output + Delta = L within −133 dB |
| Ceiling automation | A host-rate multiplicative smoother; its value travels with the audio: to the curve delayed by the up-path, to the safety clip and Auto Gain by the engine delay | Sweep residue peak −19.7 dB re Ceiling aligned, −12.9 unaligned (Hard, 4×, Linear); Auto Gain on the undelayed Ceiling overshoots by up to +2.35 dB (Linear, derived) |
| Input (PLAN Settled 108) | Folded into one effective Ceiling c' = Ceiling / Input on the raw input; after the clip 1/Ceiling (Auto Gain on) or Input's gain (off) | Auto Gain −Ceiling − Input dB within 2.9·10⁻⁶ dB; at Input 0 dB bit-identical to the chain before (*Input: the effective Ceiling*) |
| CPU (study code, stereo, 48 kHz, Warm) | Re-set the budget: 4× ≤ 1.5 %, 16× ≤ 4.5 % (Linear) | Linear 1.36 % (4×), 4.42 % (16×), 8.60 % (32×); Minimum 0.94, 3.29, 6.26 % |

## Sources

| Source | What the clip takes | Read |
|---|---|---|
| J. D. Parker, V. Zavalishin, E. Le Bivic, *Reducing the Aliasing of Nonlinear Waveshaping Using Continuous-Time Convolution*, DAFx-16, 2016 | first-order ADAA; its linear response (x[n] + x[n−1])/2 | per `../../../../basalt/src/dsp/character/NOTES.md` (read in full there in Basalt's M0); not re-read here |
| S. Bilbao, F. Esqueda, J. D. Parker, V. Välimäki, *Antiderivative Antialiasing for Memoryless Nonlinearities*, IEEE SPL 24(7), 2017 | second-order ADAA in divided-difference form | **not verified** (Basalt's M0 read the abstract only). The formula used below was checked here against direct integration (*Antialiasing*, the self-test) |
| F. Esqueda, S. Bilbao, V. Välimäki, *Aliasing Reduction in Clipped Signals*, IEEE TSP 64(20), 5255–5267, 2016, doi:10.1109/TSP.2016.2585091 | polyBLAMP: a correction only around the clipping points, linear region untouched, no overshoot beyond the clipping level (per the abstract) | abstract only (search result, 2026-12-04); not implemented here (*Rejected and deferred*) |
| F. Esqueda, V. Välimäki, S. Bilbao, *Antialiased Soft Clipping Using a Polynomial Approximation of the Integrated Bandlimited Ramp Function*, EUSIPCO 2015 | the soft-clipper counterpart of polyBLAMP | title and record only, **not verified** |
| JUCE 9.0.5, `modules/juce_dsp/processors/juce_Oversampling.{h,cpp}`, `filter_design/juce_FilterDesign.cpp` | the stage specifications of the constructor, the 16× limit of its assertion, the Thiran integer-latency delay, the FIR coefficients stored as float | read (the CPM cache) |
| `../../../../umber/src/dsp/chain/SaturatorChain.{h,cpp}` | one engine per factor, crossfades, constant latency by integer pads | read |
| `../../../../../common/dsp/Oversampler2x.h`, `common/dsp/OpAmpClip.h` | the shared half-band cascades (measured as alternatives), the exact-antiderivative style | read |
| `../../../../basalt/src/dsp/character/NOTES.md` | second-order ADAA with C5, the ε study, the structure of this file | read; its C5 is reproduced here to all printed digits by an independent fit |

## The curves

**Domain** (`PLAN.md`, *Modes*, Settled 14). With the Ceiling c > 0 the curve acts on
u = x / c. Each side is a function on a = |u| ≥ 0 with knee start t and knee end e = 2 − t:

```
g(a) = a                              a ≤ t
g(a) = a − k (a − t)²,  k = 1/(2(e − t))   t < a < e
g(a) = 1                              a ≥ e
```

and y = c · g(|u|) · sign(u). Hard is t = e = 1 (k = 0, no knee segment); Soft t = 0.5, k = 0.5;
Smooth t = 0.25, k = 1/3; **Warm** uses Soft's side for u ≥ 0 and Smooth's for u < 0.

- **Continuity** (derived, checked on a 10⁻⁴ grid over |u| ≤ 6): g is continuous and C¹ for Soft,
  Smooth and Warm (slope 1 at t, 0 at e; at 0 Warm's two sides both have slope 1); Hard is C⁰ with
  a corner at 1. Every curve has |g| ≤ 1 exactly, slope in [0, 1].
- **PLAN's table is right** (derived; checked):

| Mode | t | t in dB | e | e in dB | g(1) (a peak at the Ceiling) |
|---|---|---|---|---|---|
| Hard | 1 | 0 | 1 | 0 | 1 (0 dB) |
| Soft | 0.5 | −6.021 | 1.5 | +3.522 | 0.875 (−1.160 dB) |
| Smooth | 0.25 | −12.041 | 1.75 | +4.861 | 0.8125 (−1.804 dB) |

  In general g(1) = 1 − (1 − t)/4. PLAN's "+4.9 dB" is +4.861 dB rounded; nothing to correct.
- **The linear segment is computed on x, not on u** (Galena's design): y = x when |x| ≤ t·c, never
  c·(x/c), which is not bit-exact in floating point. This is what makes Off bit-identical below
  the knee (*Antialiasing*).

### Antiderivatives

First (G = ∫₀ g) and second (G2 = ∫₀ G) antiderivatives per side, a ≥ 0:

```
segment      G(a)                               G2(a)
a ≤ t        a²/2                               a³/6
t < a < e    a²/2 − k (a − t)³/3                a³/6 − k (a − t)⁴/12
a ≥ e        Ge + (a − e)                       G2e + Ge (a − e) + (a − e)²/2
             Ge  = e²/2 − k (e − t)³/3
             G2e = e³/6 − k (e − t)⁴/12
```

| Mode side | Ge | G for a ≥ e | G2e |
|---|---|---|---|
| Hard | 1/2 | a − 1/2 | 1/6 = 0.1666667 |
| Soft | 23/24 = 0.9583333 | a − 0.5416667 | 0.5208333 |
| Smooth | 1.15625 | a − 0.59375 | 0.7526042 |

Signed: g odd per side, so for u < 0 with the negative side's constants
G(u) = G_neg(|u|) and G2(u) = −G2_neg(|u|). G agrees with adaptive quadrature of g to 8.9·10⁻¹⁶ at
13 points in [−5.3, 4] per mode (`py/curves.py`); G2 is checked through ADAA2 (*Antialiasing*, the self-test).

## Antialiasing

### What the PLAN asked, and the tension

`PLAN.md` asks for first-order ADAA at every factor including Off. First-order ADAA's response to a
signal that stays in the linear segment is L1 = (x[n] + x[n−1])/2 at the oversampled rate: half an
oversampled sample of delay and a two-tap low-pass (derived; measured through the chain, `passband`):

| Host rate | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|
| 44.1 kHz, at 20 kHz | −16.74 dB | −2.42 | −0.563 | −0.138 | −0.0345 | −0.0086 |
| 48 kHz, at 20 kHz | −11.74 dB | −2.01 | −0.474 | −0.117 | −0.0291 | −0.0073 |
| 96 kHz, at 20 kHz | −2.01 dB | −0.474 | −0.117 | −0.0291 | −0.0073 | (capped) |
| delay, host samples | 0.5 | 0.25 | 0.125 | 0.0625 | 0.03125 | 0.015625 |

At Off that is −3 dB at fs/4 (11.0 kHz at 44.1, 12.0 at 48), and Off is no longer bit-identical
(measured: 102 400 of 102 400 idle samples differ). From 2× to 16× it fails the ±0.01 dB passband
gate; 32× passes (−0.0086 dB at 44.1 kHz).

### Candidates, measured

All at 48 kHz, Hard (the worst mode), sines 1–15 kHz 12 dB over the Ceiling. "Aliasing" is the
worst non-harmonic energy over the frequencies **before** the safety clip (*Aliasing* for the
method); "peak" is the largest sample after ↓OS, dB re Ceiling. Off has no resampler, so its column
does not depend on the filter.

| Scheme | Idle at Off | Passband to 20 kHz (2× / 4× / 16×) | Aliasing Off / 2× / 4× / 8× / 16× / 32× (dBc) | Peak Off / 2× / 4× / 16× |
|---|---|---|---|---|
| bare curve, no ADAA | bit-identical | filters only (±0.0001 dB) | −9.0 / −20.9 / −35.6 / −44.7 / −59.9 / −68.3 ¹ | 0 / +2.6 / +2.1 / +2.0 ¹ |
| (a) first-order ADAA everywhere, droop accepted | broken (−11.74 dB at 20 kHz) | −2.01 / −0.474 / −0.029 dB | −19.7 / −36.5 / −57.5 / −73.1 / −96.8 / −106.1 | 0 / +2.0 / +2.0 / +2.0 |
| (a′) bare at Off, first-order ADAA after a pre-filter from 2× (C8 at 2×, C6 from 4×, *Pre-filters*) | bit-identical | ±0.0072 / 0.0008 / 0.0001 | −9.0 / −35.5 / −58.0 / −73.1 / −96.7 / −106.2 | 0 / +2.0 / +2.0 / +2.0 |
| (b) ADAA on the residual r = u − g(u) only, linear part undelayed | bit-identical | filters only | −27.7 / −40.1 / −58.8 / −73.6 / −96.9 / −106.2 | **+10.6 / +7.1 / +4.0 / +2.2** |
| (b′) the residual averaged over a centred window [n − ½, n + ½] (one sample of delay) | not measured (delayed one sample by design) | filters only | −21.3 / −35.2 / −62.2 / −74.7 / −97.9 / −110.0 ² | **+7.5** / (+4.6 / +4.4 / +4.3 with Minimum filters ²) |
| (c) bare at Off, first-order ADAA from 2× (no pre-filter) | bit-identical | −2.01 / −0.474 / −0.029 dB | −9.0 / as (a) | as (a) |
| **(e) recommended: bare at Off, ADAA1 + C8 at 2×, ADAA2 + C5 from 4×** | **bit-identical** | **±0.0072 / 0.0019 / 0.0001** | **−9.0 / −35.5 / −80.3 / −101.5 / −114.0 / −111.8** | 0 / +2.0 / +1.9 / +2.0 |
| (e′) second-order ADAA everywhere, no pre-filter | broken (−5.95 dBc aliasing figure is mostly droop) | −7.3 dB at 2× (44.1 kHz) | −6.0 / −48.2 / −79.3 / −101.3 / −128.8 / −129.9 ² | — |

¹ ran with a steeper linear-phase variant (stage 1 tw 0.0375, all stages −110 dB); ² with the
Minimum design at −120 dB, hence the lower floor at 16× and 32×. Every other entry: the
recommended Linear oversampler. Sources: `out/alias_schemes_hard*.csv` (¹, ²), `out/alias_rec1.csv`
((a), (a′), (b)), `out/gridA.csv` ((e)), `out/passband.csv`.

Findings:

- **(b) cannot hold the Ceiling.** With the linear part undelayed and the residual half a sample
  late, the clipped region outputs c·(1 + (u[n] − u[n−1])/2): the overshoot is half a sample's step
  (derived). Measured after ↓OS it is +10.6 dB at Off and +7.1 dB at 2×; the safety clip then
  hard-clips it back (aliasing with the clip −10.25 dBc at Off, no better than the bare curve's
  −9.0). Any "exact linear part + smoothed residual" overshoots by (I − S)x, the part of the input
  the smoothing S removes (derived), so (b′) only moves the term to second order (+7.5 dB at Off).
- **(c) fixes idle but leaves 2×–16× outside the passband gate.**
- **(a′) and (e) need a pre-filter**, and with it the passband gate holds everywhere. Placed
  **before** the curve, the pre-filter cannot break the Ceiling: the curve is still the last stage
  before ↓OS (Galena's design; a compensator after the curve, as Basalt's, would ring past it).
- **Second order wins by 20–28 dB from 4×** at the same filters (Hard 4×: −80.3 against −58.0 dBc;
  8×: −101.5 against −73.1; Soft 4×: −84.1 against −65.0) for ≈ 0.35 % of a core more at 4×
  than plain first order (*CPU*). At 2× its droop (−7.3 dB at 20 kHz, 44.1 kHz) is too deep to pre-compensate
  sensibly (C5 reaches only ±0.18 dB and boosts +16.8 dB near the oversampled Nyquist), so 2× keeps
  first order.
- **Off has no good antialiasing under a host-rate guarantee.** Every scheme that smooths at Off
  either filters the passband (a) or overshoots and is clipped back by the safety clip (b, b′).
  Off runs the bare curve; its aliasing is what Off costs.

### The recommended scheme

| Factor | Curve | Linear part L (small signals) | Delay of the curve stage |
|---|---|---|---|
| Off | bare: y = x below the knee, c·g(x/c) above | x | 0 |
| 2× | C8, then first-order ADAA | (x̃[n] + x̃[n−1])/2, x̃ = C8 x | 4 oversampled samples (2 host) |
| 4×, 8×, 16×, 32× | C5, then second-order ADAA | (x̃[n] + x̃[n−1] + x̃[n−2])/3, x̃ = C5 x | 3 oversampled samples (3/M host) |

**First order** (Parker et al.), on the normalised path between the previous and the current
pre-filtered sample, both normalised by the **current** Ceiling c[n]: a = x̃[n−1]/c[n],
b = x̃[n]/c[n],

```
A1(a, b) = (G(b) − G(a)) / (b − a)                      the mean of g over [a, b]
y[n] = c[n] · clamp (A1, −1, 1)
```

evaluated by segment so that only pairs straddling a segment boundary divide:

- both in the linear segment: y = (x̃[n−1] + x̃[n])/2, computed on the un-normalised samples, the
  same expression as L (so Delta is exactly 0, *Delta*);
- both in one knee: A1 = (a + b)/2 − k ((a−t)² + (a−t)(b−t) + (b−t)²)/3 (for the negative knee,
  with a, b → −a, −b: (a + b)/2 + k ((−a−t)² + (−a−t)(−b−t) + (−b−t)²)/3), no division;
- both clipped on one side: ±1;
- otherwise the quotient; if |b − a| < ε1 = 10⁻⁶, g((a + b)/2).

**Second order**, twice the second divided difference of G2 over a = x̃[n−2]/c[n], b = x̃[n−1]/c[n],
d = x̃[n]/c[n] (Basalt's form, `../../../../basalt/src/dsp/character/NOTES.md`, *Antialiasing*):

```
D(p, q) = (G2(p) − G2(q)) / (p − q)        (|p − q| < ε2: G((p + q)/2))
A2      = 2 (D(d, b) − D(b, a)) / (d − a)
if |d − a| < ε2:  m = (d + a)/2, δ = m − b,  A2 = (2/δ) (G(m) + (G2(b) − G2(m))/δ)   (|δ| < ε2: g((m + b)/2))
y[n]    = c[n] · clamp (A2, −1, 1)
```

with the shortcuts: all three in the linear segment, y = (x̃[n] + x̃[n−1] + x̃[n−2])/3 on the
un-normalised samples; all three clipped on one side, ±1. ε2 = 10⁻⁵ (Galena's design, double).

**Ill-conditioning** (measured): the shortcuts leave a division only for samples that straddle a
segment boundary. **Self-test** (study `selftest`), per mode, points uniform in [−3, 3]: A1
against a 4000-point midpoint rule for the mean of g over [a, b], on 4000 pairs, a quarter of them
with |b − a| ≤ 10⁻⁷; A2 against a 1500 × 1500 midpoint rule for the simplex average (below, in
the coordinates λ₁ = s, λ₀ = (1 − s)w with density 2(1 − s)), on 1200 triples, 1000 of them with
|d − a| ≤ 10⁻⁷ (the fallback). **Max error 4.0·10⁻⁸ (A1), 1.8·10⁻⁷ (A2 general), 3.3·10⁻⁷ (A2
fallback)**, the quadratures' own resolution on those points. Against an exact reference the
algorithm's own error is larger where samples sit next to a segment boundary (study `adaa2dump`,
`py/adaa2_exact.py`: the double A2 with ε2 = 10⁻⁵ and the clamp against 2·G2[d, b, a] in mpmath at
60 digits, 10 000 triples per mode and kind; near-boundary triples lie within 10⁻⁹ … 10⁻² of ±t or
±e with spacings in the same range, the fallback kind with |d − a| in 10⁻¹² … 10⁻⁵): **max 4.4·10⁻⁶ (Smooth, near −e), 2.6·10⁻⁶ (Soft),
3.4·10⁻⁶ (Warm), 1.9·10⁻⁶ (Hard)**; uniform triples in [−3, 3] stay ≤ 5.3·10⁻¹². It comes from
rounding in the quotients at spacings just above ε2 (≈ ε_mach·|G2|/ε2²) and from the midpoint
substitutes below it: about −107 dB re c on isolated samples, harmless for sound. M1's self-test
compares against an exact reference with a tolerance of 10⁻⁵ and samples near t, e and ±1 with
small spacings. No aliasing floor above the filters' stop band (−109.5 dB) appeared at any factor
(*Aliasing*).

**Bound by the Ceiling** (derived): A1 is the mean of g over an interval, and A2 equals the mean of
g over the 2-simplex {λ₀d + λ₁b + λ₂a, λ ≥ 0, Σλ = 1} with uniform weight (Hermite–Genocchi:
2·G2[d, b, a] = 2∫_Δ g(Σλᵢxᵢ) dλ, |Δ| = ½). Both are averages of values in [−1, 1], so
|A1|, |A2| ≤ 1 in exact arithmetic and |y[n]| ≤ c[n]. The clamp removes rounding (an ulp or two in
the knee shortcut; up to ≈ 10⁻⁷ in an ill-conditioned quotient). The pre-filter acts before the
curve, so it changes what reaches the curve, never the bound.

**A moving Ceiling** (Galena's design): every sample's average is taken of the **current** curve
c[n]·g(·/c[n]) along the straight path between the stored un-normalised samples, each
normalised by c[n]. The output is then bounded by c[n] whatever the Ceiling did, the stored state
is the input only (no normalised history to rescale), and the linear-segment shortcut does not
depend on c at all. The alternative (normalising each sample by its own c) also stays bounded, but
averages two different curves.

**Mode switch:** both curves read the same pre-filtered history x̃, so the incoming curve's ADAA
needs no warm-up; the 20 ms crossfade of two values each bounded by c[n] is bounded by c[n].

### Pre-filters

Symmetric FIRs before the curve, at the oversampled rate, fitted minimax on |20 log₁₀ |L·C||
over 0–20 kHz at 44.1 kHz·M (the narrowest case), sum of taps 1 (`py/precomp.py`). Even length
for first order and odd for second, so L·C has an integer delay.

```
C8 (2×, first order)  = [ −0.021214722181, 0.121289615333, −0.366438455397, 0.766363562246,
                          0.766363562246, −0.366438455397, 0.121289615333, −0.021214722181 ]
C5 (second order)  4× = [ 0.14143573309, −0.894271950347, 2.505672434514, −0.894271950347, 0.14143573309 ]
                   8× = [ 0.117890630443, −0.804629079507, 2.373476898128, −0.804629079507, 0.117890630443 ]
                  16× = [ 0.11276120224, −0.784361939001, 2.343201473521, −0.784361939001, 0.11276120224 ]
                  32× = [ 0.111520909194, −0.779415964561, 2.335790110735, −0.779415964561, 0.111520909194 ]
```

| Pre-filter | L·C flat to 20 kHz (44.1 / 48 / 96 kHz) | max |C| | Σ|c| |
|---|---|---|---|
| C8 at 2× | ±0.00717 / 0.00717 / 0.00717 dB | +4.08 dB at 0.333·M·fs | 2.55 |
| C6 at 4× (first order, scheme (a′) only) | ±0.00072 dB | +2.16 dB at 0.277·M·fs | 1.94 |
| C5 at 4× | ±0.00181 dB | +13.2 dB at the oversampled Nyquist | 4.58 |
| C5 at 8× / 16× / 32× | ±0.000026 / < 10⁻⁶ / < 10⁻⁶ dB | +12.5 / +12.3 / +12.3 dB | 4.2 / 4.1 / 4.1 |

The 4× C5 is Basalt's to all printed digits (an independent fit). Shorter fits fall short:
C4 (first order) ±0.024 dB at 4×, C6 at 2× ±0.054 dB, C3 (second order) at 4× ±0.045 dB.
(a′)'s C6 for 8×, 16×, 32× is in `py/precomp.py`'s output; (e) does not use it.
C5's +13 dB lift near the oversampled Nyquist meets only the up-sampler's stop band (≤ −109 dB),
so it lifts images to about −96 dB before the curve. **An input just under the knee can touch it
after C** (C's gain below 20 kHz at 44.1 kHz reaches +2.41 dB for C8 at 2× and +1.53 dB for C5
at 4×, computed; Σ|c| bounds a pathological sample peak): "idle" means nothing reaches the knee **after the pre-filter**; the gates use a small
signal (*Gates*).

**The pre-filter changes where high frequencies clip.** The curve sees C·x, so a component at f
reaches the knee (in Hard, the Ceiling) at c/|C(f)|, not at c (derived; |C(f)| from the taps,
`py/cgain.py`). Hard's clip onset in dB re Ceiling:

| Pre-filter, rate | 5 kHz | 10 kHz | 12 kHz | 15 kHz | 18 kHz | 20 kHz |
|---|---|---|---|---|---|---|
| C8 at 2×, 44.1 kHz | −0.14 | −0.56 | −0.81 | −1.30 | −1.93 | −2.41 |
| C8 at 2×, 48 kHz | −0.12 | −0.48 | −0.68 | −1.08 | −1.61 | −2.02 |
| C5 at 4×, 44.1 kHz | −0.09 | −0.37 | −0.54 | −0.85 | −1.24 | −1.53 |
| C5 at 4×, 48 kHz | −0.08 | −0.31 | −0.45 | −0.71 | −1.04 | −1.29 |
| C5 at 8× / 16×, 44.1 kHz | −0.02 / −0.01 | −0.09 / −0.02 | −0.13 / −0.03 | −0.21 / −0.05 | −0.30 / −0.07 | −0.37 / −0.09 |

So at 2× and 4× Hard is no longer clean right up to the Ceiling above about 10 kHz, and the onset
of high content differs between Live 4× and Render 16× by up to 1.4 dB at 20 kHz (44.1 kHz). The
Ceiling itself is untouched: the curve is still bounded by c.

### Rejected and deferred

- (a), (b), (b′), (c): measured above.
- **polyBLAMP** (Esqueda et al. 2016) corrects only the samples around each clipping point, keeps
  the linear region exact (so Off could stay idle-identical with a one- or two-sample delay) and is
  stated not to overshoot the clipping level. It needs each crossing's fractional position and
  slope, covers the hard corner only, and the soft knees (C¹, a jump in g″ at t and e) need the
  integrated BLAMP of the EUSIPCO 2015 paper. As the safety clip's correction, rejected by #52 (*Final
  stages against the safety clip*): worse than the bare clip at its worst on the band-limited tones it
  gets. **For Off, deferred to 1.1**: on plain host-rate sines (#52's code, 48 kHz, two-point) it
  improves every frequency at +12 dB (9 kHz −15.0 → −32.7 dBc, 15 kHz −9.9 → −18.6) and at +2 dB up
  to 9 kHz (−28.7 → −36.2), worse from 11–12 kHz at +2 dB (12 kHz −20.4 → −16.6).
- **Higher than second order** (and IIR kernels): not tried; at 16× second order already sits at
  the filters' floor.

## Oversampling

### JUCE's constructor falls short

`dsp::Oversampling (channels, factorLog2, type, isMaxQuality = true)` builds stage n (0 = host
↔ 2×) with transition 0.10·(½ at n = 0) up, 0.12·(½ at n = 0) down, and stop bands of
**−90 + 10n dB up and −75 + 10n dB down** (`juce_Oversampling.cpp`): the inner stages get
*weaker*, −45 dB on the way down at 16×. JUCE's half-band design passes to (0.5 − tw) of the stage's
input rate, so the first stage passes to 0.45·fs up and 0.44·fs down: at 44.1 kHz, 20 kHz lies in
its transition band. The study's 32× column extends the formula to a fifth stage by hand.
Measured (study, `filters`: impulse responses through up and down; "rejection" is the worst
response at any oversampled frequency that lands in 0–20 kHz, |F − k·fs| ≤ 20 kHz, k ≥ 1):

| Filter (JUCE constructor, max quality) | Rate | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|
| FIR: passband deviation to 20 kHz | 44.1 kHz | 0.082 dB | 0.083 | 0.088 | 0.094 | 0.117 |
| FIR: passband deviation | 48 kHz | 0.0016 | 0.0045 | 0.0088 | **0.042** | **0.060** |
| FIR: alias rejection | 44.1 / 48 kHz | −40.8 / −75.6 dB | −40.8 / −71.2 | −40.8 / −64.1 | −40.8 / −49.6 | −40.8 / −55.4 |
| FIR: image rejection | 48 kHz | −92.6 | −83.0 | −77.2 | −65.4 | −53.6 |
| FIR: latency (host samples) | any | 49 | 59.5 | 64.25 | 66.125 | 66.875 |
| IIR: alias rejection | 44.1 / 48 kHz | −51.5 / −85.3 | −51.5 / −76.1 | −51.5 / −57.8 | −51.5 / −57.9 | −49.9 / −50.6 |
| IIR: low-frequency group delay | any | 3.137 | 4.433 | 4.951 | 5.211 | 5.308 |

`isMaxQuality = false` is worse again (FIR −25.4 dB rejection at 44.1 kHz). The constructor also
**asserts `isPositiveAndBelow (newFactor, 5)`** (16× at most), so 32× must be built stage by stage. `setUsingIntegerLatency (true)`
adds a Thiran all-pass: measured on the FIR cascade it bends the phase by 15–76° near 20 kHz
(64.97° at 4×, 48 kHz), so it is **not linear phase**; Galena keeps it off and pads itself.

### The recommended oversampler

`juce::dsp::Oversampling<float>` built with the default constructor, `clearOversamplingStages()`,
then one `addOversamplingStage (type, twUp, dbUp, twDown, dbDown)` per stage, the same up and down:

| Filter | Stage 1 (host ↔ 2×) | Stage n = 2 … 5 |
|---|---|---|
| **Linear** (`filterHalfBandFIREquiripple`) | tw 0.045, −110 dB | tw 0.25, −110 dB |
| **Minimum** (`filterHalfBandPolyphaseIIR`) | tw 0.045, −110 dB | tw 0.9·(0.5 − 0.4535/2ⁿ⁻¹): 0.245925, 0.3479625, 0.39898125, 0.424490625; −110 dB |

tw 0.045 puts stage 1's pass edge at 0.455·fs (20.07 kHz at 44.1 kHz) and its stop edge at
0.545·fs, which folds to 20.07 kHz: nothing that lands under 20 kHz sits in the transition. An
inner stage only has to pass what stage 1 passes (0.4535·fs), so its transition may widen to
0.5 − 0.4535/2ⁿ⁻¹ (in JUCE's normalisation at that stage).

Measured (study, `filters`, 44.1/48/96 kHz; identical at all three rates unless shown):

| | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|
| **Linear**: delay (host samples, all frequencies) | 79 | 86.5 | 90.25 | 92.125 | 93.0625 |
| Linear: passband deviation to 20 kHz | 0.00006 dB | 0.00009 | 0.00009 | 0.00009 | 0.00009 |
| Linear: image / alias rejection (96 kHz: −110.2 from 4×) | −109.5 dB | −109.3 / −109.4 (44.1 kHz) | −109.5 | −109.5 | −109.5 |
| Linear: L1 norm of the decimator (pre-clip peak bound) | +5.75 dB | +6.62 | +6.81 | +6.86 | +6.87 |
| **Minimum**: group delay at 100 Hz / 20 kHz, 48 kHz | 4.087 / 13.00 | 5.438 / 14.59 | 5.988 / 15.17 | 6.267 / 15.45 | 6.367 / 15.55 |
| Minimum: passband deviation | < 0.000005 dB | < 0.000005 | < 0.000005 | < 0.000005 | < 0.000005 |
| Minimum: worst image / alias rejection | −115.5 dB | −115.2 | −115.2 | −115.2 | −115.2 |
| Minimum: L1 norm of the decimator (pre-clip peak bound) | +11.74 dB | +11.92 | +11.94 | +11.95 | +11.95 |

Inner FIR widths, measured at 44.1 kHz: fixed tw 0.10 / 0.15 / 0.20 / 0.25 give 113.69 / 102.44 /
96.81 / 93.06 samples at 32×, all at −109.5 dB; tw 0.3 breaks JUCE's FIR design (−70.7 dB, ±0.005
dB passband), and so does the rate-scaled width of the Minimum row (0.9·…: −84.3 dB at 16×). tw
0.25 is the widest that met its specification. At −100 dB on every stage Linear costs 73 / 79.5 /
82.75 / 84.375 / 85.1875 samples (T = 86) but rejects only −95.6 dB; at −120 dB stage 1 alone
costs 87 samples. −110 dB keeps the resampler under the 16× curve aliasing (≈ −114 dBc).
JUCE's FIR design does not quite reach its −110 dB: it sets the order from a closed-form fit and
builds an approximately equiripple filter, measured (#47) −109.48 dB over stage 1's stop band with
float taps and −109.57 dB with double ones, so float is not what sets the floor. *Linear's own
stages* (below) replace those taps.

`common/dsp/Oversampler2x.h` was measured as the alternative (`LinearPhaseHalfBand<34, 6, 4, 3>`
and `HalfBandPair<8>(0.04), <4>(0.22), <2>(0.3)`, per sample in double): Linear 68.5 / 74.75 /
76.875 / 77.69 / 78.09 samples, rejection −92.5 … −104.2 dB (44.1 / 48 kHz); Minimum −99.3 dB to 4× but −72.8 dB
from 8× with the light inner pairs (cascades beyond 8× do not exist there; built for the study).
CPU 1.03 % at 4× Linear against JUCE's 0.63 %. **No shared-code change is needed**: JUCE with
these stage settings meets every figure, so PLAN's fallback to `common/dsp` is not taken.

**Rates and the cap** (Settled 27): 32× runs at 44.1 and 48 kHz (1.411 and 1.536 MHz), 16× at 88.2
and 96, 8× at 176.4 and 192. The stage designs are normalised, so their delays in host samples are
the same at every rate (measured identical at 44.1, 48 and 96 kHz).

### Linear's own stages (#47)

Since #47 Linear phase runs Galena's own half-band FIRs (`clip/HalfBand.h`), not JUCE's
`filterHalfBandFIREquiripple`; Minimum keeps JUCE's IIR. Same lengths as JUCE's design gives the
same specification (JUCE's order n = 39 for stage 1 at tw 0.045, 7 for an inner stage at 0.25:
4n + 3 = 159 and 31 taps), so each stage delays by exactly JUCE's 79 and 30·2⁻ⁿ host samples and
every D(M), pad and T stays as *Latency* tables it (Settled 18). The taps are true equiripple
(Parks–McClellan, the half-band trick: `scipy.signal.remez (L/2 + ½ taps, [0, 0.5 − tw], [1], fs = 1)`
for g, then h = g upsampled by 2 and halved, 0.5 at the centre; SciPy 1.11.4, grid density 64),
stored as float:

| Stage | Taps | Stop band, JUCE's design | Galena's (float taps) | Passband ripple, JUCE's / Galena's |
|---|---|---|---|---|
| 1 (host ↔ 2×), tw 0.045 | 159 | −109.48 dB | **−116.14** (−116.04) dB | ±2.9·10⁻⁵ / ±1.4·10⁻⁵ dB |
| 2 … 5, tw 0.25 | 31 | −87.23 dB at the stop edge (−136.8 above 0.396, where audio folds at stage 2) | **−136.51** (−136.07) dB | ±3.8·10⁻⁴ / ±1·10⁻⁶ dB |

Polyphase, per sample, two ring buffers per direction written twice so the branch is contiguous:
one multiply per stored tap pair and the centre tap as a delay. The output does not depend on the
block size. Delta's decimator writes L − y into the cascade's top buffer and runs `down()` alone
(`Resampler::top`, `down`), as it did with JUCE. The decimator's L1 norm moves by under 0.01 dB
(residue bounds, measured by `GalenaMeasure residue`: −0.564, +1.145, +1.513, +1.602, +1.624 dB re c,
2×–32×). CPU: not yet measured on a quiet machine (perf is void above load average 2, Settled 73);
the same multiplies as JUCE's FIR, without its shift of the whole history every sample.

## Latency

Every engine's small-signal path is the resampler plus the curve stage's linear part (*The
recommended scheme*). Measured through the chain below the knee (`passband`, 44.1/48/96 kHz,
identical):

| Engine delay D(M), host samples | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|
| Linear | 0 | 81 (79 + 2) | 87.25 (86.5 + 0.75) | 90.625 | 92.3125 | 93.15625 |
| Minimum, group delay at 100 Hz | 0 | 6.087 | 6.188 | 6.363 | 6.454 | 6.461 |

**Reported latency T = ⌈max D(M)⌉ over the factors the rate allows** (Galena's design), the same
for Live and Render:

| Host rate | Linear: T, ms | Minimum: T, ms |
|---|---|---|
| 44.1 kHz | 94, 2.132 ms | 7, 0.159 ms |
| 48 kHz | 94, 1.958 ms | 7, 0.146 ms |
| 88.2 kHz | 93, 1.054 ms | 7, 0.079 ms |
| 96 kHz | 93, 0.969 ms | 7, 0.073 ms |
| 176.4 / 192 kHz | 91, 0.516 / 0.474 ms (computed in M0 from the 8× delay; measured in M1) | 7 (computed in M0; measured in M1) |

**Pads.** Every D(M) of the Linear chain is a multiple of 1/M (measured above), so T − D(M) is an
exact delay of an integer number of oversampled samples (Galena's design): at 44.1/48 kHz the pad is
94 host samples at Off, 13 at 2×, and **27 oversampled samples** at 4×, 8×, 16× and 32× (6.75,
3.375, 1.6875, 0.84375 host samples). Place it before the curve (linear, so the bound is
untouched) or split it into a host-rate part and an oversampled remainder. Then every Linear engine
is the same pure delay of T to within its passband ripple, so a factor crossfade cannot comb, and
Off at idle is the input delayed by T, bit for bit. Umber pads at the host rate only because its
JUCE latencies are integers; Galena's are not.

Minimum's delay is not constant over frequency. Pad each engine by round((7 − D(M))·M)
oversampled samples: 2, 3, 5, 9, 17 at 2×…32×, leaving the low-frequency delay within 0.087
samples of 7 (2×; ≤ 0.017 from 8×). At 20 kHz their group delays still differ, 15.00 (2×) to
15.64 (32×) samples before the pads at 48 kHz (whole chain, `passband`), 15.91 to 16.18 after:
how far a factor crossfade dips near 20 kHz with Minimum was not measured in M0. **Measured in M1**
(clicks gate, reported; 15 and 19 kHz through every neighbouring factor switch and 4× to the top, 44.1,
48, 96 kHz): −0.05 dB worst (15 kHz, 2× → 4×, 44.1 kHz). The dip follows the steady engines' phase
difference at that frequency (≤ 12°), not the group-delay difference, which overstates it. PLAN's "rounded, remainder not reported" would report 6 and run 0.46 samples late; ⌈⌉ with
pads reports what Off delivers.

**Bypass**: the dry path is the input delayed by the integer T (one delay line per channel), the
crossfade as Umber's. Off is that same delay plus the curve, so below the knee Bypass and Off
cross-fade between identical samples.

**Filter change** reports a new T (Linear 94 ↔ Minimum 7 at 48 kHz) with PLAN's fade-out, switch,
fade-in.

## Overshoot after down-sampling, and the safety clip

The curve is bounded by c in the oversampled domain; the down-sampler is a linear filter, so its
output is bounded by c·Σ|h|, h the decimator's equivalent impulse response normalised to unity DC
gain, and exceeds c by at most c·(Σ|h| − 1) (derived). Two quantities follow, per factor and
filter: **the pre-clip peak** is bounded by 20·log₁₀ Σ|h| re Ceiling, and **the safety-clip
residue** (what it removes, pre − post) by 20·log₁₀ (Σ|h| − 1). In Warm the 5 Hz blocker follows
the decimator, so the bound is the L1 norm K of the two in series (decimator, then the blocker at
the host rate; study `l1warm`, `out/l1warm.csv`; at Off the blocker alone, Σ|h| = 1.9993). The
decimator's figures are the same at every rate; Warm's are at 48 kHz (44.1 kHz within 0.01 dB,
96 kHz up to 0.08 dB higher: Minimum 16× +13.83 / +11.86):

| Bound, dB re Ceiling | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|
| Linear: pre-clip peak / residue | 0 / none | +5.75 / −0.56 | +6.62 / +1.15 | +6.81 / +1.52 | +6.86 / +1.61 | +6.87 / +1.63 |
| Minimum: pre-clip peak / residue | 0 / none | +11.74 / +9.14 | +11.92 / +9.38 | +11.94 / +9.41 | +11.95 / +9.42 | +11.95 / +9.42 |
| Warm, Linear: pre-clip peak / residue | +6.02 / −0.01 | +9.33 / +5.70 | +9.90 / +6.55 | +10.03 / +6.75 | +10.06 / +6.79 | +10.07 / +6.80 |
| Warm, Minimum: pre-clip peak / residue | +6.02 / −0.01 | +13.63 / +11.61 | +13.75 / +11.76 | +13.77 / +11.78 | +13.77 / +11.78 | +13.77 / +11.78 |

These are hard bounds, reached only by a pathological input; the measured figures below sit well
under them.

Measured: the largest sample before the safety clip, dB re Ceiling, Ceiling −6 dBFS, mono, 1 s
per signal with the first 0.4 s skipped; sines 1–15 kHz in 1 kHz steps, naive host-rate squares at 100 Hz,
1 kHz, 3 kHz, uniform white noise, each with its peak at +6, +12 and +24 dB over the Ceiling; the
worst of the three levels (`overshoot`, `out/gridC.csv`):

| Filter, rate | Signal | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|---|
| Linear, 44.1 kHz | sines / squares / noise | 0.00 / 0.00 / 0.00 | 2.28 / 0.36 / 3.87 | 2.03 / 1.38 / 3.99 | 2.08 / 1.74 / 4.53 | 2.09 / 1.62 / 4.26 | 2.09 / 1.07 / 4.29 |
| Linear, 48 kHz | | 0.00 / 0.00 / 0.00 | 2.24 / 0.35 / 3.87 | 2.00 / 1.30 / 3.99 | 2.07 / 1.59 / 4.53 | 2.09 / 1.52 / 4.26 | 2.09 / 1.00 / 4.29 |
| Linear, 96 kHz | | 0.00 / 0.00 / 0.00 | 1.48 / 0.29 / 4.11 | 1.50 / 1.09 / 3.89 | 1.55 / 1.38 / 4.38 | 1.56 / 1.28 / 4.30 | — |
| Minimum, 44.1 kHz | | 0.00 / 0.00 / 0.00 | 4.11 / 2.40 / 8.00 | 4.22 / 2.62 / 8.33 | 4.30 / 3.51 / 8.94 | 4.32 / 3.77 / 8.97 | 4.32 / 3.78 / 8.98 |
| Minimum, 48 kHz | | 0.00 / 0.00 / 0.00 | 4.46 / 2.42 / 8.52 | 4.46 / 3.04 / 8.33 | 4.51 / 3.79 / 8.94 | 4.57 / 3.98 / 8.97 | 4.57 / 3.99 / 8.98 |
| Minimum, 96 kHz | | 0.00 / 0.00 / 0.00 | 4.46 / 1.97 / 8.75 | 4.46 / 2.28 / 8.97 | 4.51 / 3.00 / 8.81 | 4.57 / 3.22 / 8.99 | — |

These are Hard; Soft and Smooth are within 0.03 dB of it at every entry (at +24 dB every mode is
nearly square). Warm adds its DC blocker's tilt: squares +0.1 … +0.6 dB, noise up to +0.15 dB,
and at Off 0.11 / 0.67 / 0.44 dB where the other modes read 0; on low frequencies far more, up to
+2.54 dB on a 20 Hz sine and +2.76 dB on low-passed noise (*DC blocker*). The
largest figures come from the highest level; at 1 kHz the Linear overshoot is 0.054 / 0.090 / 0.75
dB (4×, +6 / +12 / +24 dB), Minimum 0.25 / 0.69 / 2.53 dB. Pink noise (Kellet's filter on uniform
noise, then two first-order 20 Hz high-passes; peaks +11.6 / +17.6 / +29.6 dB over the Ceiling; 48
kHz, 4× and 16×, every mode): Linear 1.79–4.63 dB, Minimum 5.16–8.09 dB (`out/gridC_pink.csv`).

- **Why sines reach +2 dB:** a sine above 6.7 kHz clipped to a near-square keeps only its
  fundamental under 20 kHz after ↓OS, a sine of 4/π times the Ceiling (+2.1 dB); the 2.24–2.28 dB
  at 2× is the 20–24 kHz transition adding a little. Minimum phase misaligns the harmonics that
  remain below 20 kHz (fundamentals under 6.7 kHz) and reaches 4.1–4.6 dB on sines. **PLAN's "typically 0.1–1 dB" holds only for low
  fundamentals at moderate drive.**
- **What the safety clip removes** (noise, 48 kHz, Linear 4×, +6 / +12 / +24 dB): peak −8.1 /
  −5.5 / −4.7 dB re Ceiling, RMS −23.3 / −20.2 / −19.0 dB; Minimum: peak +3.1 / +3.7 / +4.1 dB, RMS
  −16.2 / −13.4 / −12.2 dB. Per mode, factor and filter in `out/gridC.csv`.

### What the safety clip does to aliasing

The safety clip is a hard clip at the host rate, so whatever it removes aliases like an
un-oversampled clipper. Measured with the aliasing method (*Aliasing*), Hard, +12 dB, Linear,
48 kHz, non-harmonic energy **before / after** the safety clip:

| Fundamental | 1 kHz | 3 kHz | 5 kHz | 7 kHz | 9 kHz | 11 kHz | 13 kHz | 15 kHz |
|---|---|---|---|---|---|---|---|---|
| 4× | −117 / −56 | −104 / −39 | −100 / −31 | −96 / −25 | −87 / −29 | −81 / −21 | −83 / −21 | −81 / −22 |
| 16× | −139 / −55 | −145 / −38 | −124 / −30 | −120 / −25 | −139 / −29 | −117 / −21 | −115 / −21 | −133 / −21 |
| Soft 4× | −143 / −75 | −126 / −41 | −114 / −31 | −113 / −26 | −103 / −29 | −88 / −21 | −89 / −21 | −84 / −22 |

**After the safety clip every factor from 2× measures about the same, worst −20.7 to −21.5 dBc
(Linear) and −17.4 to −18.4 dBc (Minimum, worst at fundamentals whose harmonics overshoot most),
for every mode, at 44.1 and 48 kHz; at 96 kHz −30.2 to −32.4 (Linear) and −25.1 to −27.0 dBc
(Minimum)** (`out/gridA.csv`). Above 9 kHz (no harmonic left under 20 kHz) both filters give the
same figures, before and after the clip. On high, heavily clipped content the safety clip,
not the oversampling, sets the aliasing. This contradicts PLAN's "adding a little aliasing on the
residue only" and is the main finding of this study (*Proposed changes*, 1).

A look-ahead safety limiter was measured as the alternative that keeps the exact sample-peak
guarantee (gain = the minimum over H samples of min(1, c/|v|), then two box filters with spans
B1 + B2 − 1 = H, applied to v delayed by H − 1; Galena's design for the study; 48 kHz, Linear,
fundamentals 1–15 kHz in 2 kHz steps; `out/alias_lim*.csv`, `out/alias_safety1.csv`): worst after
it over 4× and 16×, Hard / Soft: **H = 8: −38.7 / −39.5 dBc; H = 32 (0.67 ms): −39.2 / −42.6;
H = 128: −42.0 / −46.8; H = 480 (10 ms): −58.9 / −59.2**, against −20.7 / −20.8 with the clip.
Better by 18–38 dB, never near the pre-clip figures: the gain the limiter must apply on a high
sine depends on where its peaks fall between samples, which modulates it (#52: most of what it
leaves lies within ±100 Hz of the tone and its harmonics; *Final stages against the safety clip*).
It costs H − 1 samples of latency and is a limiter (gain riding) on programme.

## Aliasing

**Method** (for `GalenaMeasure`): Ceiling −6 dBFS (c = 0.5); a sine of amplitude 4c (+12.04 dB
over the Ceiling) on bin k of N = 16384 at the host rate, k the odd integer nearest to f·N/fs, so
the run is periodic in N and every alias lands on its own bin; f from 1 to 15 kHz in 500 Hz steps;
processed in 512-sample blocks from reset for (P + 1)·N samples, P = 1 (P = 3 in Warm, so the 5 Hz
blocker has settled: its initial transient is e^−21 down after 0.68 s), the last N analysed by an
unwindowed FFT. Harmonic bins h·k ≤ N/2 (h ≥ 1) are excluded; **non-harmonic energy** is the sum
of |X[b]|² over the remaining bins b in ⌈20·N/fs⌉ … ⌊20000·N/fs⌋ (DC excluded), in dB re
|X[k]|². The worst single bin is reported too. The figures below are **before the safety clip**
(after ↓OS and the DC blocker); after it, *What the safety clip does to aliasing*.

Worst over 1–15 kHz, recommended scheme, Linear (`out/gridA.csv`; Minimum is identical up to 4×
and 0–4.5 dB lower from 8×, where its deeper stop band shows):

| Rate | Mode | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|---|
| 44.1 kHz | Hard | −9.0 | −29.3 | −70.6 | −98.4 | −114.0 | −111.9 |
| | Soft | −9.4 | −30.0 | −74.1 | −112.5 | −114.3 | −112.0 |
| | Smooth | −9.8 | −30.9 | −79.6 | −110.7 | −114.5 | −112.2 |
| | Warm | −9.6 | −30.4 | −76.2 | −112.5 | −114.4 | −112.1 |
| 48 kHz | Hard | −9.0 | −35.5 | −80.3 | −101.5 | −114.0 | −111.8 |
| | Soft | −9.4 | −36.8 | −84.1 | −113.7 | −114.3 | −111.9 |
| | Smooth | −9.8 | −38.3 | −88.9 | −113.4 | −114.5 | −112.1 |
| | Warm | −9.6 | −37.6 | −83.5 | −113.5 | −114.4 | −112.0 |
| 96 kHz | Hard | −20.9 | −58.0 | −101.4 | −120.3 | −121.0 | — |
| | Soft | −22.3 | −65.0 | −115.8 | −122.3 | −122.0 | — |
| | Smooth | −24.1 | −77.8 | −117.6 | −123.3 | −123.3 | — |
| | Warm | −23.1 | −65.5 | −117.3 | −122.8 | −122.6 | — |

Hard is the worst mode everywhere, as PLAN assumed. At 44.1 kHz 4× the worst fundamental is
15.0 kHz (−70.6; −71.9 at 14.5 kHz; ≤ −79.0 below 14.2 kHz). From 16× the Linear figure is
the resampler's floor (−109.5 dB stop band), not the curve: 32× reads 2 dB *higher* than 16×.

**Proposed gate limits** (before the safety clip, per mode and factor, every rate and filter: each
mode's measured worst over 44.1, 48 and 96 kHz and both filters, `out/gridA.csv`, plus 3 dB,
rounded up to the whole dB):

| Mode | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|
| Hard (worst measured) | −6 (−9.03) | −26 (−29.32) | −67 (−70.64) | −95 (−98.42) | −111 (−114.04) | −108 (−111.76) |
| Soft | −6 (−9.37) | −27 (−30.00) | −71 (−74.10) | −109 (−112.45) | −111 (−114.29) | −108 (−111.92) |
| Smooth | −6 (−9.77) | −27 (−30.91) | −76 (−79.61) | −107 (−110.73) | −111 (−114.52) | −109 (−112.12) |
| Warm | −6 (−9.57) | −27 (−30.44) | −73 (−76.23) | −109 (−112.54) | −111 (−114.40) | −109 (−112.01) |

Per mode, so a regression of the antialiasing in Soft, Smooth or Warm is caught too (one set of
Hard limits would leave those modes 7–13 dB of slack at 4×: Soft −74.1, Smooth −79.6 against −67). The 16× and 32× entries, and Soft,
Smooth and Warm from 8×, sit on the resampler's stop band (−109.5 dB), not on the curve: if M1's
resampler differs from the study's, they move with it. The method's 500 Hz grid can miss a worse
fundamental between its steps: a 100 Hz grid from 13 to 16 kHz at 44.1 kHz, 4×, Linear
(`out/alias_fine_44_4.csv`) finds every mode's worst at 15.1 kHz, Hard −70.51, Soft −74.00, Smooth
−79.56, Warm −76.19 dBc, within 0.13 dB of the 500 Hz grid's worst and inside the limits above.

PLAN's planning targets: −70 dBc at 4× passes at 44.1 kHz, but only by 0.6 dB (−70.64; 0.5 dB on
the finer grid), too thin to gate on, and by 10 dB at 48 kHz; −90 dBc at 16× is 24 dB slack. These
limits are regression guards at the measured level, not audibility claims: whether −67 dBc at
15 kHz is audible was not assessed (no ANMR, as Basalt's, was computed). A gate after the safety
clip can only pin today's figures (−20.7 dBc Hard, Linear; per frequency in `out/gridA.csv`):
propose it as a reported figure, not a limit, unless *Proposed changes* 1 is decided otherwise.

**Gate limits as built (PLAN Settled 72, then 121).** M1's chain read a floor about 3 dB above the
study's (Linear, 16× and 32×: −110.9 dBc against −114.0), so the entries on the stop band were
re-derived from the product (Hard 16×, 32× −107; Soft, Smooth, Warm 8× −107, 16× and 32× −108).
*The stop-band floor* (below) found why and lowered the floor with Linear's own stages; the same
rule on the full grid after it (`GalenaMeasure aliasing`, 2026-12-11) gives **16× −114 and 32× −114
dBc for every mode, 8× Soft −110, Smooth −108, Warm −110 dBc**. The entries the curve sets (Off,
2×, 4×, Hard 8×) are unchanged; the product reads within 0.4 dB of the study there (*Measured in
M1*).

### The stop-band floor (#47)

Why M1's 16× floor read −110.9 dBc against the study's −114.0 with the same JUCE stages. **Measured
(study)**, a scratch harness (not kept) in `GalenaTests`: the product's `CurveStage` between JUCE
resamplers built as M1's, one channel, the *Aliasing* method, Hard, 48 kHz, 16×, with the up path
or the down path swapped for an exact one (the sine computed at the oversampled rate; a brick wall,
the oversampled spectrum read under 20 kHz):

| Up / down | Worst over 1–15 kHz, pad 0 | 12.0 kHz, pad 0 / pad 27 |
|---|---|---|
| JUCE float / JUCE float | **−114.02 dBc** (9.5 kHz): the study | −114.06 / **−110.92**: M1's chain |
| JUCE double / JUCE double | −114.04 | |
| JUCE float / exact | −113.84 (12.0 kHz) | −113.84 / −113.84 |
| exact / JUCE float | −120.01 (12.0 kHz) | −120.01 / −120.01 |
| exact / exact (the curve alone) | −126.12 (14.0 kHz) | −133.74 |

- **Not float against double**: JUCE's `Oversampling<double>` reads within 0.02 dB.
- **Not the window**: the processor (through `Rig`) and the harness read the same bins within
  0.01 dB at 9.5, 12 and 13 kHz once the harness has the product's pad.
- **The pad.** At 12 kHz the worst bin is fs − 3f (11 991 Hz), where two leaks through stage 1's
  stop band land together: the up-sampler's image at fs − f, which the curve intermodulates with the
  fundamental's harmonics (alone −113.8 dBc), and the down-sampler's alias of the third harmonic at
  3f (alone −120.0 dBc). Their relative phase follows the pad between them modulo M (the decimator
  keeps one oversampled phase in M): over pads 0 … 15, 12 kHz reads −116.84 … −110.92 dBc, worst at
  11, and the product's pad at 16× is 27 ≡ 11 (*Latency*). 9.5 and 13 kHz move under 0.4 dB. The
  study ran without pads, at a phase where the two half cancel.

So M1's −110.9 was the honest figure for JUCE's stages (the study's −114.0 a favourable phase),
and the floor itself is JUCE's stage 1 at −109.5 dB. The latency fixes the lengths and the pads
(Settled 18), so the remedy is a better filter at the same length: *Linear's own stages*, 6.7 dB
deeper. With them (harness, the same grid): pad 0 −118.75 dBc, pad 11 −117.37 (12.0 kHz, worst);
the up path alone −120.21, the down path alone −123.98. Through the processor, worst over every
mode and both filters (full grid): 16× −117.13 (44.1 kHz) and −117.37 dBc (48 kHz), 32× −117.49,
Hard, Linear; Minimum, untouched, now reads within 1 dB of Linear (−117.81 … −119.42 dBc at 16× and
32×). The floor is restored and sits 3.1 dB under the study's.

## DC blocker

Warm only (Settled 26), after ↓OS and before the safety clip (Settled 19):
`myzel::dsp::DcBlocker` (`common/dsp/Filters.h`), a first-order TPT high-pass, 5 Hz (Galena's
design: the baseline, kept). Computed (`py/dc.py`, 48 kHz):

| High-pass | 10 Hz | 20 Hz | 50 Hz | Step response to −60 dB |
|---|---|---|---|---|
| **1st order, 5 Hz** | −0.969 dB, +26.6° | **−0.263 dB, +14.0°** | −0.043 dB, +5.7° | 220 ms, no undershoot |
| 1st order, 3 Hz | −0.374, +16.7° | −0.097, +8.5° | −0.016, +3.4° | 366 ms |
| 2nd-order Butterworth, 5 Hz | −0.263, +43.3° | −0.017, +20.7° | 0.000, +8.1° | 295 ms, undershoot −0.21 |

PLAN's −0.26 dB and 14° at 20 Hz are confirmed. Second order is flatter in level but turns the
phase more and rings; no reason to change.

**How much DC Warm makes** (derived from the curve, `py/curves.py`, `py/dc.py`; dB re Ceiling):
sines peaking at −6 / −3 / 0 / +3 / +6 / +12 / +24 dB re Ceiling give −48.8 / −39.2 / −34.7 /
**−34.4** / −40.1 / −47.3 / −59.6 dB of DC; Gaussian noise (8th-order Butterworth low-pass at
20 kHz, 4 s at 48 kHz) peaking at 0 / +6 / +12 / +24 dB gives −74.6 / −45.7 / −39.8 / −53.1 dB.
The maximum lies between the knees' ranges (peaks 0 to +3 dB), where the two sides differ most.

**It pushes Warm past the Ceiling, mostly on bass.** Two effects add up. Removing Warm's DC
lowers the negative flat tops below −c by the DC (a steady 1 kHz sine at +6 dB: −1.0099c,
+0.086 dB, derived). Far larger is the high-pass's **tilt of clipped low frequencies**: a clipped
waveform holds ±c for a large part of each half period, and a 5 Hz first-order high-pass (τ =
31.8 ms) lets that flat top sag and overshoot at the next edge, the more the lower the frequency
(a square of period P peaks at 2/(1 + e^(−P/2τ)) of its level, +2.76 dB at 20 Hz, derived). The
safety clip takes it off. Measured at Off (study `overshootlf`, `out/overshoot_lf.csv`: 2 s per
signal, the first second skipped; dB re Ceiling, pre-clip peak / what the safety clip removes; sines
at 44.1 kHz, their pre-clip peaks at 48 and 96 kHz within 0.01 dB):

| Warm at Off, input over the Ceiling | 20 Hz | 31.5 Hz | 50 Hz | 100 Hz | 250 Hz | 1 kHz | noise low-passed at 100 Hz |
|---|---|---|---|---|---|---|---|
| +6 dB | +1.01 / −18.2 | +0.71 / −21.4 | +0.48 / −24.9 | +0.29 / −29.3 | +0.17 / −34.0 | +0.11 / −38.1 | +0.59 … +0.78 / −20.5 … −23.0 |
| +12 dB | +1.91 / −12.2 | +1.34 / −15.6 | +0.91 / −19.2 | +0.50 / −24.6 | +0.23 / −31.6 | +0.09 / −40.1 | +1.51 … +1.63 / −13.7 … −14.4 |
| +24 dB | **+2.54 / −9.4** | +1.76 / −13.0 | +1.17 / −16.8 | +0.61 / −22.7 | +0.26 / −30.4 | +0.07 / −41.7 | **+2.56 … +2.75 / −8.6 … −9.3** |

The noise is white noise through two first-order 20 Hz high-passes and two first-order low-passes
at 100 Hz, normalised to its peak (the range is over 44.1, 48 and 96 kHz). With oversampling the
Warm figures are the same within 0.02 dB (Linear) and reach +2.76 dB with Minimum (noise, 48 kHz,
4×); Hard, Soft and Smooth on the same signals stay ≤ +0.28 dB (Linear) and ≤ +0.89 dB (Minimum)
on the noise, ≤ +0.98 dB (Linear) and ≤ +2.75 dB (Minimum) on the sines. The earlier sines (1–15 kHz) and 100 Hz
squares never reached this region. Settled 19's "removing DC can never push a peak past the
Ceiling" is true of the order (the clip comes after) but not of the blocker itself: **in Warm the
safety clip hard-clips bass**, removing up to 0.34c (−9.4 dB re c) on a 20 Hz sine at +24 dB, at
every factor including Off (*Proposed changes*, 9). A lower cutoff shrinks the tilt (2 Hz: +1.26 dB
for the 20 Hz square, derived) at the cost of a slower settle and of Warm's DC passing longer after
a mode switch; not measured.

**Mode switch** (PLAN, *Modes*): the blocker runs on the chain's output in every mode and its output
is crossfaded in over the same 20 ms as the curves: out = v + w·(HP(v) − v), w the Warm ramp. Its
state then holds the current mode's (zero) DC, so on entering Warm, Warm's DC (≤ −34.4 dB re
Ceiling) passes and decays with τ = 31.8 ms: a step of at most 0.019c through a 5 Hz high-pass
(derived). On leaving Warm, the blocker is settled on Warm's DC and fades out with the curve.

## Delta

Settled 15: Delta is what the clip removes, at the main output's gain. Exact formulation
(Galena's design):

1. In the oversampled domain, per sample: **D = L − y**, L the scheme's linear part (Off: x; 2×:
   (x̃[n] + x̃[n−1])/2; 4× and up: (x̃[n] + x̃[n−1] + x̃[n−2])/3) and y the curve's output.
   Below the knee y is computed by the very expression of L (*The recommended scheme*), so
   **D is exactly 0** (measured: 0 non-zero samples in 102 400·M idle samples, every scheme and
   factor). This replaces PLAN's x − f(x), which equals it only at Off.
2. D goes through a down-sampler of its own with the engine's design, and in Warm through a second
   DC blocker with the same crossfade weight w. JUCE's `dsp::Oversampling` has no down-only path:
   `processSamplesDown` reads the stage buffers `processSamplesUp` fills, and `OversamplingStage`
   is private (`juce_Oversampling.cpp`, `processSamplesDown`; `juce_Oversampling.h`). So Delta
   needs a second instance (or the engine built with two more channels) whose up-path output is
   overwritten with D before `processSamplesDown`, a full up and down pass with its own state, or a
   hand-written decimator on JUCE's coefficients. Since ↓OS is linear and time-invariant, two
   identical decimators started together give down(y) + down(D) = down(L) (the measurement below
   used three separate resamplers). If the Delta decimator runs only while Delta is on or fading,
   its first ≈ T samples after it starts lie inside the 20 ms switch crossfade.
3. Plus the safety clip's residue at the host rate, pre − post.
4. × Auto Gain × Output, as the main output.

Then Output + Delta = (Warm: HP of) the down-sampled L, which is the latency-aligned input through
the resampler and the pre-filter, a pure delay of T within the passband ripple (Linear). Measured
without the DC blocker and safety clip (they are linear and exact by construction): max
|down(y) + down(D) − down(L)| ≤ **−133.6 dB re max |down(L)|** (worst, Minimum, 2×; Linear
−135.1 … −137.6 dB; Off ≤ −162.6 dB), every mode, Off, 2×, 4× and 16× (8× and 32× not run),
uniform noise of ±4c, 51 200 samples, 48 kHz (`delta`, `out/delta.csv`). "0 below the knee" was
measured from reset, on noise of ±0.24c at Off and ±0.072c with oversampling (Smooth, the lowest
knee); after clipping stops, Delta's tail through the down-sampler was not examined.

## Ceiling automation

- **The smoother** (Galena's design): `juce::SmoothedValue<…, Multiplicative>` at the host rate,
  20 ms, on the linear Ceiling (a straight line in dB); c[n] is computed once per host sample.
  **As built (M1, PLAN Settled 71):** followed by a 1 ms moving average, so a ramp bends into and
  out of its slope instead of stepping in slope; settled, c is the smoother's value exactly.
  **As built (M1, PLAN Settled 76):** each smoother value is held on its target's side (`min` rising,
  `max` falling). JUCE's float ramp multiplies by a rounded step every sample, so its error grows
  with the ramp's length and it drifts past the target before it lands: up to 3.5·10⁻⁵ relative at
  48 kHz, 8.3·10⁻⁵ at 96 kHz and 2.0·10⁻⁴ at 192 kHz (hundreds to over a thousand float ulp near 1;
  a float copy of JUCE's ramp over every pair of 0.1 dB Ceilings; the M1 audit's own simulation read up
  to 4.8·10⁻⁴). After the 1 ms average that put c, and so the output, up to 6.7·10⁻⁶ over a 0 dB
  Ceiling at 192 kHz (the simulation gives the same figure); the average of values on one side of
  every target asked for cannot pass them either. c therefore never leaves the range of the Ceilings asked
  for (the ceiling gate and `ChainTests` check it against the parameter).
- **The Ceiling travels with the audio.** Within an oversampled block the curve uses c of the host
  sample its input came from: delay the c stream by the path up to the curve, round(D_up), D_up =
  (D(M) − d_curve)/2 + d_curve (the up and down stages have equal specifications, d_curve the
  curve stage's own delay, 2 (2×) or 3/M host samples), hold it for the M oversampled samples. The
  safety clip uses c delayed by the engine's full delay, round(D(M)) (= T − pad when the pad
  follows the curve; with all pads in front, T). Both bounds then refer to the same audio.
  **As built (M1, PLAN Settled 70):** not held and not rounded: oversampled sample m of host sample
  j reads c at j + p + m/M on the straight line between host samples, delayed by floor(D_up), p =
  floor(D_up) − D_up in (−1, 0] (`EnginePlan::curvePhase`, `CurveStage::setCeilingPhase`). Held and
  rounded, the curve's c lagged the safety clip's and Auto Gain's by (M − 1)/2M + round(D_up) − D_up,
  0.63 / 0.53 samples (Linear 4× / 16×, 48 kHz, measured from the gain error on clipped tops), so a
  ramp's gain error stepped at its start and end (*Measured in M1*, Clicks). With a constant
  Ceiling both read the same samples.
- **Auto Gain uses the same delayed value** as the safety clip, 1/c[n − round(D(M))] (or T with
  all pads in front), and so does Delta's gain. Driven by the undelayed c[n], as PLAN's "exactly
  −Ceiling dB … smoothed (20 ms)" invites, the gain moves T samples ahead of the audio it scales,
  and on a downward Ceiling move the peak-matched output rises above its 0 dB reference by
  c[n − T]/c[n] (derived): the 20 ms multiplicative smoother moves 24 dB in 960 samples at 48 kHz,
  0.025 dB per sample, so a 0 → −24 dB step overshoots by +2.35 dB with Linear (T = 94) and
  +0.18 dB with Minimum (T = 7); a 6 dB step by +0.59 dB (Linear).
- Measured (`sweep`, 48 kHz, mono, 256-sample blocks, Ceiling stepping 0 ↔ −24 dB every 0.25 s
  through the smoother, input peaking at 0 dBFS, 2 s, the first 2048 samples skipped): what the
  safety clip removes, dB re the safety clip's c, aligned / not aligned (not aligned: curve and
  safety clip both read the undelayed c[n]):

| Linear | Hard 997 Hz sine | Soft sine | Warm sine | Hard noise |
|---|---|---|---|---|
| 4×, residue peak dB re c | −19.7 / −12.9 | −20.9 / −13.6 | −12.0 / −8.4 | −4.2 / −3.5 |
| 4×, largest overshoot | 0.85 / 1.77 dB | 0.75 / 1.65 | 1.94 / 2.80 | 4.18 / 4.46 |
| 16×, residue peak | −19.2 / −12.2 | −20.3 / −13.0 | −12.0 / −8.1 | −3.3 / −2.7 |

  The aligned sweep stays close to the static figure (a 1 kHz sine at +24 dB, 4×: 0.75 dB). With
  Minimum the overshoot (2.5–2.6 dB static at 1 kHz) dominates and alignment changed the residue by
  ≤ 0.31 dB. At Off Hard and Soft leave no residue; Warm leaves −14.6 dB re c (overshoot 1.48 dB),
  aligned or not: Warm's DC scales with c, so each Ceiling ramp is a DC step the 5 Hz blocker
  passes (inferred from Hard and Soft leaving none). **The guarantee itself holds either way** (the safety clip uses the c it is given);
  alignment decides how much hard clipping a sweep adds.

## Input: the effective Ceiling (PLAN Settled 108, 2026-12-11)

The user's decision (PLAN.md Settled 108): **Input** g, −24 … +24 dB, before the clip, and Auto Gain
−Ceiling − Input dB, so the output's peaks land where the input's were. Built after M3, before the
first release; everything here is **measured (product)** or **derived**.

- **One effective Ceiling** (derived): every curve is c · f(x / c), so clipping g·x at c is
  g · c' · f(x / c') with **c' = c / g**: the chain runs on the raw input against c', the curve, its
  ADAA, the safety clip, the DC blocker and Delta unchanged, and after the safety clip the gain is
  g with Auto Gain off and **1/c with it on** (g · 1/(c · g), i.e. −Ceiling − Input dB on the
  Input-scaled signal). 1/c' there, as first proposed, would put every clipped peak at 0 dBFS
  instead of at the input's own peak (a −10 dBFS bus, Input +10, Ceiling −6: 0 dBFS against the
  −10 dBFS the user asked for; `ChainTests` checks −10.000 dBFS).
- **Its range** is +24 … −48 dB (15.85 … 0.0040). Nothing in the path depends on the absolute scale:
  the curves, their antiderivatives and ADAA run in normalised units u = x / c' in double, so ε₁ and
  ε₂ and the knee shortcuts are where they were relative to the knee; the safety clip is a compare
  and a sign copy at any c'; the resamplers and the DC blocker are linear; the multiplicative glide
  is a straight line in ln c' at any level. What does change with scale: the input is sanitised to
  ±1000 on the raw scale (+60 dBFS, so up to +84 dBFS on the Input-scaled one); and at c' = −48 dB a
  0 dBFS sample is u = 251 (a sanitised ±1000, 2.5·10⁵). Runs within one region take the shortcuts; a
  run that crosses the knee from far above has a large outer span, which divides the rounding of the
  general formula's inner differences (growing with u²) back down, and the result is clamped to ±1, so
  the Ceiling holds whatever it is. The same regime exists at a −24 dB Ceiling for inputs up to ±1000
  (u to 15 850); not measured separately for Input.
- **The glide** (Settled 110): c and g each go through the Ceiling's glide (`Glide`: 20 ms
  multiplicative ramp held on its target's side, then the 1 ms average, *Ceiling automation*), and c'
  = c_s / g_s per host sample. One glide on c' and another on g would leave g · c' off c during a move,
  so the Input-scaled signal could pass the Ceiling with Auto Gain off; with the quotient, g · c' is c
  to the float rounding of one division and one product, and never over it (below). c' is delayed to the curve as c was, c' to
  the safety clip and c and g to the gain after it by T (Settled 38, 70).
- **The guarantee, restated:** before Auto Gain and Output, no sample of the Input-scaled signal
  exceeds the Ceiling. As built, the safety clip holds the raw signal at c' as the same float, and
  fl(c' · g) ≤ c: the quotient c / g rounds to the nearest float, which put the product one ulp over c
  on 5 703 of the 115 921 static 0.1 dB Ceiling × Input pairs (never at Ceiling 0 dB; +1.1·10⁻⁷
  relative), so `GalenaChain::quotientCeiling` takes c' one float step down wherever c' · g > c
  (PLAN.md Settled 117). One step always suffices: an ulp is at least 2⁻²⁴ of c', so the stepped c' is
  under c / g, its exact product under c, and a product under a float rounds to it at most. At g = 1 it
  never fires (Input 0 dB bit-identical). With Auto Gain off and Output 0 dB the output is that
  product, so it never passes c. `ChainTests` checks every static pair and 200 000 random ones (17 388
  stepped, none over, none more than one step from c / g).
- **Bit-identity at Input 0 dB:** g is exactly 1 (`gainFor`), c / 1 and x · 1 are exact, the Auto
  Gain crossfade runs between 1 and 1/c as before: the chain is the one before Input bit for bit
  (the 8 goldens −273 dB, unchanged; the identity tests unchanged).
- **The scope's feed** stores the input and kept extremes times g and c as its Ceiling
  (`../feed/NOTES.md`, Settled 111).

**Measured** (`GalenaTests "[input]"`, `GalenaMeasure` with the Input rows, Settled 113):

| What | Figure |
|---|---|
| The user's case (`ChainTests`): a 97 Hz sine at −10 dBFS, Input +10, Ceiling −6 dB, every mode, Off / 2× / 4× / 16×, both filters | Auto Gain on: peaks at −10.000 dBFS (Off in Hard, Soft and Smooth within 10⁻⁵ dB, oversampled and Warm within 0.01 dB); off: −6.000 … −6.00002 dBFS (the Ceiling); Bypass −10.000 dBFS |
| Input g against scaling the signal by g (`ChainTests`, Auto Gain off, Ceiling −6, Input −12 / +9 / +24 dB, every mode, Off, 2×, 4×) | the same output within 4.2·10⁻⁷ of its peak (float rounding of c / g against g · x) |
| Auto Gain on, every sample's gain on g · kept against −Ceiling − Input dB (`GalenaMeasure autogain`, full grid: each range in 0.1 dB steps and a 6 × 5 grid, 752 pairs, every factor, both filters, 44.1 / 48 / 96 kHz) | within 2.9·10⁻⁶ dB (worst at Ceiling −24, Input −24 dB); off, against 0 dB, within 5.2·10⁻⁷ dB |
| Under automation (the same gate) | Ceiling 0 … −24 dB steps with Input 0 … +24 dB steps between them: the output peak 1.000000 of the 0 dBFS input's; Auto Gain off, Ceiling −6 dB, Input −24 … +24 dB steps: at most 1 × c, gated with no tolerance (1.0000001 × c, one float ulp, before Settled 117's step), every mode, factor, filter and rate. Shown to fail with g read T samples early (undelayed): 1.50 × c (Linear) |
| Ceiling gate with Input automated, alone and 0.125 s apart from the Ceiling's steps (272 rows) | 0 samples over c'; 0 samples whose c' leaves c / g of the steps asked for. Residue under automation (reported): Linear ≤ −2.56, Minimum ≤ +6.07 dB re c' (Ceiling alone, M1: +5.34), Warm Off −7.66 |
| Delta at Input +7.5 dB, Auto Gain off | Output + Delta − L −130.7 dB worst (Warm, 16×, Linear, 48 kHz; full grid, after Settled 117) |
| Clicks: Input sweeps 0 → +24 dB and steps at a 0 dB Ceiling | Auto Gain off −89.5 dB worst (Smooth, 2×, Minimum, 44.1 kHz; the Ceiling sweep −89.4 on the same run; full grid), on −107.2 dB |
| Input glide (gain ride under every knee, Auto Gain off) | crest −72.9 dB worst; c' at 99 % of a step in 20.33 … 20.36 ms; 0 samples turning back; Δ³ ln c' ≤ 1.08 × the design |
| Input under every knee with Auto Gain on (`ChainTests`) | the output bit-identical to Input still, while Input jumps every 500 samples over its range (Off, 4×, 16×) |
| At Input 0 dB | the 8 goldens −273 dB (unchanged), the identity tests unchanged |

The clicks gate reads steps, not timing: with g read T samples early (an unaligned gain) the Input
sweeps still pass (−86.5 dB worst); the Auto Gain off row under Input automation and the
`ChainTests` case catch that misalignment (above).

## CPU

Study code (unoptimised: per-sample double, scalar, a switch per sample, a ring-buffer FIR),
stereo, 48 kHz, 512-sample blocks, 10 s of uniform noise peaking +6 dB over a −6 dBFS Ceiling,
minimum of 3 runs, % of one core (load average 1.5–2.0 on 24 cores; `cpu`, `out/cpu_chain.csv`):

| | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|
| Linear, resampler only | 0.04 | 0.40 | 0.63 | 1.14 | 2.08 | 3.97 |
| **Linear, whole chain, Hard / Warm** | 0.08 / 0.10 | 0.65 / 0.72 | **1.18 / 1.36** | 1.97 / 2.44 | **3.46 / 4.42** | 6.96 / 8.60 |
| Minimum, resampler only | 0.04 | 0.11 | 0.24 | 0.51 | 1.01 | 2.05 |
| **Minimum, whole chain, Hard / Warm** | 0.08 / 0.10 | 0.36 / 0.42 | **0.75 / 0.94** | 1.30 / 1.76 | **2.40 / 3.29** | 4.55 / 6.26 |
| first-order ADAA everywhere (Linear, Hard) | 0.11 | 0.54 | 0.83 | 1.41 | 2.48 | 4.53 |
| JUCE constructor max quality, FIR / IIR, resampler only | — | 0.31 / 0.11 | 0.61 / 0.24 | 1.20 / 0.50 | 2.25 / 1.02 | 4.14 / 2.04 |

Warm costs more (the cause was not profiled; its DC blocker alone is ≈ 0.02 %). The resampler
alone at 16× Linear (2.08 %) already exceeds PLAN's provisional 2 %; the curve costs 0.55 % (4×)
to 2.3 % (16×, Warm) in this scalar form, which M1 can cut by processing both channels together
and by the knee shortcuts for second order. Not counted: the Delta resampler, the dry delay,
meters, and an engine crossfade (two engines for 20 ms, ≤ 2× the factor's figure). Built as a
second JUCE instance (*Delta*), Delta adds a full up and down pass while it is on or fading: the
resampler-only row above, 0.63 % (4×), 2.08 % (16×), 3.97 % (32×) Linear and 0.24, 1.01, 2.05 %
Minimum; a down-only decimator would cost less (not measured).

## Survey: open-source clippers (read 2026-12-04)

| Plugin | Licence | Formats | Clip | Oversampling | ADAA | Ceiling / true peak | Delta | Other |
|---|---|---|---|---|---|---|---|---|
| **OpenClip Multiband**, https://github.com/MistaMin/OpenClipMultiband | source MIT, binaries proprietary freeware | VST3, CLAP, LV2 (Windows, Linux, macOS); AU, AAX (macOS) | six algorithms (Honey, Flint, Ghost, Ember, Magnet, Volt), up to 6 bands | 1×–64× ("32x and 64x are for offline renders"), filter not named | yes: "fitted-slope Hann-B1 ADAA (default), adaptive moving-slope ADAA or none" | output ceiling "true-peak safe, −1.0 dB by default" | yes ("silent when nothing clips") | latency at 48 kHz 125–126 samples at 1×, 151 from 4×; "about 5 % of one core at 1×, 19 % at 4×, 56 % at 16×" (6 bands, conditions not stated) |
| **IronClip**, https://github.com/BTFLV/IronClip | MIT | VST3, CLAP (Windows, macOS), AU (macOS) | symmetric hard clip, "no hidden saturation or soft knee" | Off, 2×, 4×, 8×; cascaded linear-phase half-band FIRs (Parks–McClellan), flat "to 0.45 × the sample rate", ≥ 104 dB per stage | not mentioned | ceiling −30…0 dBFS | yes, time-aligned, at output gain | auto gain (0.4 s), clip meter, transfer curve, latency-matched bypass; latencies 63 / 69 / 71 samples |
| **PeakEater**, https://github.com/vvvar/PeakEater | GPL-3.0 | VST3, AU; LV2, CLAP and Linux "experimental" | Hard, Quintic, Cubic, Tangent, Algebraic, Arctangent | Off, 2×–32×, filter not stated | not mentioned | ceiling | not mentioned | input/output gain link, level meters, an analyser of what was "eaten" |
| **LSP Clipper**, https://lsp-plug.in/?page=manuals&section=clipper_stereo, https://github.com/lsp-plugins/lsp-plugins-clipper | LGPL-3.0 / GPL-3.0 (repository files) | CLAP, LADSPA, LV2, VST2, VST3 | "multiple sigmoid functions", Clip DC offset, DC Compensate | not mentioned on the manual page | not mentioned | LUFS limiter; overdrive protection (a compressor) | not mentioned | gain-reduction and loudness graphs, dither |
| **Airwindows ClipOnly2**, https://www.airwindows.com/cliponly2/, and **ADClip8**, https://www.airwindows.com/adclip8/ | MIT | AU (Mac), VST (Mac, Windows, Linux) | ClipOnly2: fixed clip at about −0.2 dB, "interpolates between the last unclipped sample and the clipped stuff", unclipped samples "totally untouched"; ADClip8: eight modes, stacked ClipOnly2 stages, a ceiling | not stated | no | ClipOnly2 fixed; ADClip8 ceiling control | no | ClipOnly2 has no controls |
| **ClipperClaw**, https://github.com/SpeakingColors/ClipperClaw | AGPL-3.0-or-later | VST3 planned (Linux, Windows, macOS); "There is no plugin yet" | Hard, Smooth (default), Warm; In, Out, Ceiling, Knee, Dry, Wet | Off, 2×, 4×, 8× | "ADAA plus oversampling" (default, not described) | scope with a draggable ceiling line | not mentioned (level-matched A/B) | design mock-up only |

Not found: SoftClipBtw (a search snippet named it; its repository returned 404 on 2026-12-04).
Commercial references stay in `PLAN.md` (elphnt CLIP, Slate Digital Bus Clipper).

**What the release text may honestly claim** (if M1's gates confirm the figures): four memoryless
modes, every one ending exactly at the Ceiling; a sample-peak guarantee at every oversampling
factor and filter; oversampling Off to 32× (capped at 1.6 MHz), separately for playing and
rendering, linear or minimum phase, with antiderivative antialiasing at every factor from 2×;
bit-transparent at Off below the knee; Delta at the output's gain; AGPLv3, Linux first, VST3,
CLAP, LV2, Standalone. **Not**: "first" anything; "the only" open clipper with ADAA (OpenClip),
with Delta (IronClip, OpenClip), with 32× (PeakEater; OpenClip 64×), or with linear phase
(IronClip); no true-peak claim (OpenClip has one, Galena does not).

## Gates: what M1's `GalenaMeasure` should run

- **Ceiling:** compare every output sample before Auto Gain and Output with the float c the safety
  clip used for that sample (zero exceptions); signals and levels as PLAN, plus the sweep above.
- **Safety clip residue:** report peak and RMS per mode, factor, filter, rate (*Overshoot after down-sampling*); gate
  the residue peak (pre − post) against the bound of that factor and filter, 20·log₁₀ (Σ|h| − 1):
  Linear −0.56 (2×) … +1.63 dB (32×), Minimum +9.14 … +9.42 dB, none at Off; in Warm against the
  bound of decimator and blocker in series, computed per rate: at 48 kHz −0.01 dB at Off, Linear
  +5.70 … +6.80 dB, Minimum +11.61 … +11.78 dB (*Overshoot after down-sampling*, table). Signals include PLAN's sweeps from
  20 Hz and low-passed noise, which set Warm's figures (measured residue up to −8.6 dB re c).
- **Aliasing:** the method and limits of *Aliasing*, before the safety clip; after it reported.
- **Passband / idle:** a signal below every knee **after the pre-filter** (the study used an
  impulse of 0.02c, and uniform noise of ±0.24c at Off and ±0.072c with oversampling, in Smooth,
  200 blocks of 512): Off bit-identical to the input
  delayed by T (Hard, Soft, Smooth); with oversampling, magnitude within ±0.01 dB to 20 kHz
  (measured worst ±0.0072 dB, 2×) for both filters; Linear's phase a pure delay of T (0.0000°
  measured); Minimum's group delay as tabled.
- **Delta:** as *Delta*, from reset; Output + Delta within −100 dB (measured ≤ −133.6 dB).
- **Latency:** the measured delay of every Linear engine is T exactly; Minimum's at 100 Hz within
  0.1 samples of T.
- **Auto Gain under automation:** during the Ceiling sweep the output before Output never exceeds
  the Auto-Gain reference (the input's 0 dB peak) beyond float rounding.
- **Clicks (M1, PLAN Settled 69):** Basalt's third difference, adapted to a clipper, whose steady
  output has corners (a hard-clipped 110 Hz sine's own Δ³ crest is −31 dB re its RMS): a switch from
  a to b is read as how far |Δ³y| exceeds twice the larger |Δ³| of the steady renders a and b within
  two samples (a corner reads between half and all of its slope change, by where it falls between
  samples), re y's RMS, from 5 ms before the switch to 0.4 s after; a Ceiling sweep against the
  render of the input divided by the c the clip used, at a 0 dB Ceiling (Auto Gain on). Events
  upstream of the safety clip (Ceiling, mode, factor, Live/Render, Filter) are read on the output
  with what the clip removed put back (out · before / after where it clipped): the clip is a static
  map whose corners a smooth upstream change moves to where no steady render has them. Bypass,
  Delta and Auto Gain, after it, on the output. Programme: 110 Hz (left, 2c) and 165 Hz (right,
  1.6c) at a −12 dB Ceiling; sweeps: 0 → −24 dB over 0.5 s in 0.1 dB block steps, then steps of
  12 and 6 dB every 0.25 s. **These sweep rows check only that the curve, the safety clip and Auto
  Gain read c alike**: the reference is built from the c the clip used, so a step in c itself would
  pass them.
- **Ceiling glide (M1 review, PLAN Settled 77):** how c itself moves. A gain ride: 110 / 165 Hz sines
  at −40 dBFS (under Smooth's knee at a −24 dB Ceiling), Auto Gain on, the Ceiling stepped 0 / −24 /
  −6 / −12 / 0 / −18 / −3 dB every 0.25 s, the output then the input times 1/c, read by Basalt's
  absolute crest (|Δ³| peak re RMS) at −60 dB. And the c the probe reports against the steps asked
  for, T later: 99 % of each step's distance in ln c within 15–25 ms, no sample turning back by more
  than 2 ulp, and max |Δ³ ln c| · (0.02·fs)(0.001·fs) / |ln step| ≤ 2 (the 20 ms ramp's slope bent over
  1 ms gives 1); both from c[j + T], the first sample a step at j moves, so their windows straddle the
  step's start (the M1 audit: read from the fourth sample on, a 1 % jump there passed). With an Auto Gain off sweep the clip's corners move between the steady renders'
  corners, so it would read the corners, not c; c's own trajectory is gated instead.
- **ADAA self-test:** A1 and A2 against an exact reference, ≤ 10⁻⁵, with triples near t, e and ±1
  at small spacings (*Antialiasing*). **As built (M1):** in `GalenaMeasure selftest` (group *ADAA
  against the exact mean*: uniform, near the breaks, the A2 fallback, spacings either side of ε, and
  every value within ±1; uniform A1 ≤ 10⁻¹², A2 ≤ 10⁻⁹) and `GalenaTests "[clip][adaa]"`, both from
  `tests/support/AdaaCheck.cpp` against the reference in `AdaaReference.h`. **The reference is exact
  in double** (#54): Simpson's weight at each midpoint (u − x₀ or x₂ − u) is the mean of its ends, not
  the weight of the rounded midpoint. Built in long double before, which is double on arm64 macOS and
  MSVC: next to 1 the rounded midpoint lost the weight's digits over a 10⁻¹² span, 1.0·10⁻⁴ near the
  boundaries (Hard, Soft; against the 10⁻⁵ bound) and 2.1·10⁻¹⁴ in the knee check (against 10⁻¹⁴).
  Against a `__float128` build of the same code, on 200 000 points per mode and class (near, uniform,
  fallback, about ε2): ≤ 5.0·10⁻¹⁶ in double, ≤ 2.4·10⁻¹⁹ in long double, as the old long-double form.
  The algorithm's own error against it is as against the long-double one; the self-test now draws its
  points through `PortableRandom`, the same on every platform (*Measured (product)*, the ADAA2 row). Over
  3.2 million triples near the boundaries and about ε2 from ten other seeds, ≤ 5.3·10⁻⁶.

## Measured in M0: the study

Everything ran from `/tmp/claude-1000/s/555459883660/scratchpad/galena/study/` (scratch, not
kept). M1's measure tool reproduces the figures from the methods above; the pieces:

- `src/main.cpp`, `CMakeLists.txt`: a JUCE console app on `juce::juce_dsp` from the CPM cache
  (9.0.5), `-O3 -ffp-contract=off`. Commands: `selftest`, `filters` (impulse through up and down;
  the decimator's equivalent filter from M impulses, one per oversampled phase; rejection over the
  bins with |F − k·fs| ≤ 20 kHz), `alias`, `overshoot`, `passband`, `delta`, `cpu`, `sweep`.
  Resampler names in the CSVs: `jfirc_0.045_110_110_-0.25` = Linear and `jiirc_0.045_110_110_0.9`
  = Minimum as recommended; `jfir`/`jiir` the constructor at max quality; `clin`/`cmin` the
  `common/dsp` cascades. Scheme `recA` = the recommended one. Added after the M0 reviews:
  `overshootlf` (sines 20 Hz – 1 kHz and low-passed noise), `l1warm` (the L1 bounds of the
  decimator and of decimator plus blocker), `adaa2dump` (A2 on near-boundary triples for
  `py/adaa2_exact.py`).
- `py/curves.py` (curves, antiderivatives, Warm's DC on sines, ADAA droop), `py/precomp.py` (C3 …
  C6 fits), `py/precomp8.py` (C8), `py/dc.py` (DC blocker responses, Warm's DC on noise),
  `py/summ.py` (worst case per configuration from an `alias` CSV), `py/cgain.py` (|C(f)|, the
  residue bounds), `py/adaa2_exact.py` (A2's exact reference, mpmath 1.2.1); NumPy 1.26.4, SciPy
  1.11.4.
- Results: `out/*.csv`, `out/*.txt`.

**Not measured in M0:** 176.4 and 192 kHz (computed from the normalised designs); real programme
(no corpus yet): the overshoot figures use sines, squares, white, pink and low-passed noise; an audibility
measure (ANMR) for the aliasing limits; polyBLAMP; product-quality CPU (the study code is
scalar); a down-only Delta decimator's cost; clicks of switches and crossfades (M1's clicks gate);
Warm's bass tilt at other blocker cutoffs (only derived); A1 against an exact reference near the
boundaries (A2 only).

## Proposed changes to PLAN.md

Decided 2026-12-05: all thirteen taken as recommended (PLAN.md, Settled 29–40); the two-pass
re-clip study added for M1 (Settled 41).

1. **Safety clip and aliasing (Settled 5, *Signal flow*, *Gates*).** Measured: the host-rate
   safety clip limits Hard at +12 dB to −20.7 dBc (Linear) / −17.4 dBc (Minimum) at *every*
   factor from 2× (48 kHz), against −80 dBc (4×) and −114 dBc (16×) before it; on a 1 kHz sine −56 against −117
   dBc. **Recommended: keep the clip (Settled 5 is the user's decision), change PLAN's wording from
   "a little aliasing" to the measured figures, gate aliasing before the safety clip and report it
   after.** Alternatives: (b) a look-ahead safety limiter with the same exact guarantee: −39 dBc
   at 0.67 ms, −59 dBc at 10 ms of look-ahead (Hard), plus that latency and gain riding; (c) dropping the
   sample-peak guarantee for an overshoot allowance: reverses Settled 5. Either alternative needs
   the user.
2. **ADAA per factor (*Decisions* DSP approach, *Signal flow*).** Recommended: Off the bare curve;
   2× first-order ADAA after C8; 4× and up second-order ADAA after C5 (pre-filters before the
   curve). Costs: idle is redefined (11), and at 2× and 4× high frequencies clip below the
   Ceiling, Hard by up to 2.41 dB (2×) and 1.53 dB (4×) at 20 kHz, 1.30 / 0.85 dB at 15 kHz
   (44.1 kHz), under 0.4 dB from 8× (*Pre-filters*). Alternatives: (a) first-order everywhere:
   breaks Off's identity (−11.74 dB at 20 kHz, 48 kHz) and the passband gate to 16×; (a′) first
   order with pre-filters: 20–28 dB more aliasing from 4×; (b) residual ADAA: overshoots by up to
   +10.6 dB before the safety clip; (c) first order from 2× without pre-filters: fails the
   passband gate. Evidence: *Antialiasing*.
3. ***Modes*: "so is ADAA's output (an average of curve values over an interval)"** → "an average
   of curve values over an interval (first order) or a simplex (second order)". The table's
   figures stand (−1.160, −1.804 dB; +3.52, +4.86 dB).
4. **Oversampler (*Shared infrastructure*, *Signal flow*).** JUCE `dsp::Oversampling<float>` with
   stages added by hand (*The recommended oversampler*), not the constructor (±0.08–0.12 dB
   passband and −40.8 dB alias rejection at 44.1 kHz, inner stages weaker, 16× at most), integer
   latency off. No `common/dsp` change; the fallback sentence can go. Alternative: `common/dsp`
   cascades extended (−92.5 … −104.2 dB, 1.6× the CPU at 4×).
5. **Latency (*Latency*).** Linear: 94 samples at 44.1/48 kHz (1.958 ms at 48), 93 at 88.2/96, 91
   at 176.4/192; Minimum: 7 at every rate (⌈⌉ of the longest factor's 100 Hz group delay, every
   engine padded in oversampled samples), replacing "rounded, remainder not reported". The header's
   placeholder 1.3 ms becomes 2.0 ms (Linear, 48 kHz). "The FIR cascade's integer delay" is not
   integer (79 … 93.0625 samples): pads in oversampled samples make it constant. Alternative: −100
   dB on every stage (T = 86 at 44.1/48 kHz, but −95.6 dB rejection).
6. **Safety clip residue gate (*Gates*).** "The curve's own overshoot bound found in M0" = per
   factor and filter, 20·log₁₀ (Σ|h| − 1) on the residue: Linear −0.56 … +1.63 dB, Minimum
   +9.14 … +9.42 dB re Ceiling; in Warm the bound of decimator and blocker in series, −0.01 dB at
   Off, Linear up to +6.80, Minimum up to +11.78 dB at 48 kHz (the pre-clip peak's bounds are 20·log₁₀ Σ|h|:
   Linear +5.75 … +6.87, Minimum +11.74 … +11.95 dB). Measured pre-clip worst +4.53 dB and
   +8.99 dB (white noise). Replace "typically 0.1–1 dB" by the measured ranges (*Overshoot after
   down-sampling*). Note in the Filter's description that Minimum phase overshoots about twice as
   far (sines 4.6 against 2.3 dB, white noise 9.0 against 4.5 dB).
7. **Aliasing gate limits (*Gates*, Settled 22).** Before the safety clip, per mode (*Aliasing*,
   table), every rate and filter; Hard: Off −6, 2× −26, 4× −67, 8× −95, 16× −111, 32× −108 dBc
   (PLAN's −70 at 4× passes at 44.1 kHz by only 0.6 dB; −90 at 16× is 24 dB slack). Alternatives:
   one set of Hard limits for every mode (catches no regression in Soft, Smooth or Warm at 4×);
   separate limits per rate (48 kHz, Hard: 4× −77, 8× −98).
8. **Delta (*Signal flow*, *Gates*).** "x − f(x)" → "L − y, the scheme's linear part minus the
   curve's output", down-sampled by a second down-sampler, through a second DC blocker in Warm,
   plus the safety residue. The gate's reference is the down-sampled L (DC-blocked in Warm).
9. **DC blocker (Settled 19, 26).** Keep first order at 5 Hz (−0.263 dB, 14.0° at 20 Hz). Correct
   "removing DC can never push a peak past the Ceiling": the high-pass tilts clipped bass, so Warm
   reaches +2.54 dB past the Ceiling on a 20 Hz sine at +24 dB and +2.76 dB on low-passed noise
   (+1.01 dB on a 20 Hz sine at +6 dB, +0.11 dB on a 1 kHz sine), at every factor, and the safety
   clip hard-clips that (0.34c removed on the 20 Hz sine, 0.37c on the noise): in Warm the safety
   clip shapes bass. Alternatives for the user: accept it (recommended: the guarantee holds, Warm
   is the coloured mode); a lower cutoff (2 Hz: +1.26 dB for a 20 Hz square, derived; slower
   settle, not measured); a second-order 5 Hz high-pass rings (−0.21 undershoot).
10. **Ceiling automation (*Signal flow*).** "The curve stays bounded by the smoothed Ceiling, and
    the safety clip by the same value" → the same value *delayed with the audio*: to the curve by the
    up-path, to the safety clip and to Auto Gain (and so Delta's gain) by the engine's delay (sweep
    residue −19.7 dB re c aligned against −12.9 unaligned, Hard 4× Linear; Auto Gain on the
    undelayed value overshoots the peak-matched reference by up to +2.35 dB, Linear, derived). Add
    to *Gates*: during the sweep the output before Output stays at or under the Auto-Gain reference.
11. **Idle (*The lane, applied*, *Gates*).** Idle is "nothing reaches the knee after the
    pre-filter" (below 20 kHz at 44.1 kHz C lifts up to +1.53 dB at 4× and +2.41 dB at 2×).
12. **Performance budget (Open 3).** Measured (study code): Linear 1.18–1.36 % at 4×, 3.46–4.42 % at
    16×, 6.96–8.60 % at 32×; Minimum 0.75–0.94, 2.40–3.29, 4.55–6.26 %. Proposed: Live 4× ≤ 1.5 %,
    16× ≤ 4.5 % (Linear, Warm, the worst case) with Delta off, to be tightened from M1's optimised
    code; Delta on reported, not gated (a second resampler: up to +0.63 % at 4×, +2.08 % at 16×,
    Linear); PLAN's 0.5 % / 2 % are below the resampler alone at 16× (2.08 %).
13. **References.** Add Esqueda, Bilbao, Välimäki 2016 (polyBLAMP, for Off in 1.1) and this survey;
    keep Bilbao et al. 2017 marked "formula checked numerically, paper not read".

## As built (M1)

Built 2026-12-10 to this file's *Recommended scheme*, *Pre-filters*, *Recommended oversampler*,
*Latency*, *DC blocker*, *Delta* and *Ceiling automation*. Figures below are **measured
(product)**: `GalenaTests` on the product code, `-O3 -ffp-contract=off`, x86-64 Linux.

### Files

| File | What |
|---|---|
| `clip/Curves.h` | `Side` (t, e, k and the constants of G, G2 per side), `Shape` (positive and negative side; Warm = Soft / Smooth), `g`, `G`, `G2` in double, constexpr |
| `clip/Adaa.h` | `adaa1`, `adaa2` with ε₁ = 10⁻⁶, ε₂ = 10⁻⁵; `Region` per sample (linear, knee, clipped, each side), the shortcuts, the clamp to ±1 |
| `clip/PreFilters.h` | C8 (2×) and C5 per factor (4×–32×) |
| `clip/CurveStage.{h,cpp}` | one channel's oversampled pad, pre-filter, curve (`Scheme` bare, first, second) and L; a mode crossfade of two curves on one history (`CurveBlend`) |
| `clip/Resampler.{h,cpp}` | `Resampler` (up into `top()`, down from it, latency) and `makeResampler (filter, factorIndex, maxBlock)`, two channels: Linear the cascade of `HalfBand` stages; Minimum `juce::dsp::Oversampling<float>` with its IIR stages added by hand (0.045 then 0.9·(0.5 − 0.4535/2ⁿ⁻¹), −110 dB), integer latency off |
| `clip/HalfBand.h` | Linear's half-band FIR taps (stage 1, inner stages) and one polyphase stage, both directions (*Linear's own stages*, #47) |
| `chain/Engine.{h,cpp}` | one factor × filter: up, two curve stages, down, Delta's decimator; `EnginePlan` (pads, the Ceiling's delay to the curve) |
| `chain/EngineDesign.{h,cpp}` | `design::`: the 1.6 MHz cap, D(M), T, pads, warm-up lengths, measured once per process from the engines' impulse responses |
| `chain/GalenaChain.{h,cpp}` | the chain: histories, the Ceiling's and Input's glides (`Glide`) and c' = c / g, engine and mode crossfades, Filter change, DC blockers, safety clip, Auto Gain or Input's gain, Output, Delta, Bypass; `ChainStatus`; the probe; the feed |
| `chain/SafetyClipProbe.h` | the measurement tap (before, after, c per host sample and channel) |
| `feed/ScopeFeed.{h,cpp}` | the scope and meter columns: `../feed/NOTES.md` |
| `feed/LearnPeak.h` | Learn's measurement, the raw input's peak: `../feed/NOTES.md` |

### The path per internal block

The chain cuts the host's block at 256 samples and at every event (a warm-up's or a fade's end), so
every decision falls on its own sample, whatever the host's block size. For each piece: input into
a 128-sample history (raw for Bypass, sanitised for the clip), the Ceiling's smoother into its
history; decisions (Filter, engine, mode, Delta); the active engine, and the outgoing or incoming one
during a switch, run on the input delayed by their `padHost` with c delayed by their `curveDelay`;
the engines crossfade; per channel the DC blocker always runs and is crossfaded in (Warm) or out
over 20 ms; the safety clip at c delayed by T; the probe; Auto Gain (1/c delayed by T, its on/off a
20 ms crossfade with 1) times Output; Delta = the decimated L − y, through its own DC blocker
crossfaded as the main one, plus what the safety clip removed, at the same gains; Delta's 20 ms
crossfade; Bypass's crossfade with the raw input delayed by T; the Filter change's level; the feed.

### Latency, as built

T and the pads are as *Latency*: Linear 94 / 93 / 91 at 48 / 96 / 192 kHz, Minimum 7, checked by
`[engine]` against the table. D(M) as built: Linear 81, 87.25, 90.625, 92.3125, 93.15625 (2×–32×;
JUCE's delay plus the curve stage's 4 / 3 oversampled samples, exact); Minimum 6.087, 6.188, 6.363,
6.454, 6.461, group delay at 100 Hz measured from each engine's impulse response (each signed tap times
a unit phasor: libc++'s `std::polar` returns NaN for a negative magnitude, which made D(M), Minimum's
latency, pads and every gate on them NaN on macOS, #54). Pads, oversampled
samples, 48 kHz: Linear 94 (Off, host samples), 26, 27, 27, 27, 27; Minimum 7, 2, 3, 5, 9, 17. Each
pad is split into whole host samples read from the input history and the rest (< M) in front of the
pre-filter. Measured through the processor: every Linear engine's group delay at 100 Hz and 10 kHz
is T within 10⁻³ samples; Minimum's at 100 Hz within 0.1; Off exactly T.

### Deviations and additions

- **Knee shortcuts.** Besides *Recommended scheme*'s all-linear and all-clipped shortcuts, ADAA1 and
  ADAA2 take an exact closed form when every point of the interval or simplex lies in one knee: g is
  quadratic there, so its mean needs only E[v] and E[v²] ((Σp² + Σpq)/6 on the simplex, (p² + pq +
  q²)/3 on the interval). Checked against the exact reference with the general formula.
- **Delta's decimator** is a second resampler per engine driven **down only**: each block writes
  L − y into its `top()` buffer and calls `down()`, which reads only that buffer (for JUCE's
  Minimum cascade, `top()` is its last up stage's buffer, found once by an up pass on silence). No up
  pass, so Delta costs its decimator only (table below; *CPU* expected a full pass).
- **Warm-up.** An engine that starts (a factor or Live/Render change) runs unheard until its impulse
  tail is under 10⁻⁵ of its L1 norm, then crossfades in over 20 ms: Linear 136, 139, 140, 143, 147
  host samples (2×–32×; 136, 140, 140, 144, 147 with JUCE's taps), Minimum 292, 288, 273, 252, 249
  (measured again with #47; M1 listed 289, 284, 249, 240, 239). Delta's decimators warm up the same way
  before Delta fades in; after a Filter change the new engine warms up while the output is silent,
  then fades in. A switch asked for during a crossfade waits for it to end.
- **Delta's DC blocker** starts from minus the main blocker's state when Delta comes in: in Warm the
  DC of L − y is about minus the clipped signal's, so it starts settled.
- **The DC blocker always runs**; Warm crossfades it in and the other modes out over 20 ms (the mode
  crossfade's length), so switching to or from Warm does not step. Hard, Soft and Smooth skip it at
  weight 0, so their idle stays exact.
- **The mode crossfade** mixes the two curves with a weight interpolated per oversampled sample
  between host samples; a mode switch during a running one waits for it to end.
- **Input sanitising.** The clip's input is taken as ±1000 (+60 dBFS) past that, ±inf included, and
  as 0 when NaN; samples within ±1000 pass bit for bit. Bypass's dry path is the raw input.
- **The safety clip** is a compare and a sign copy, not `min`/`max`: under denormals-are-zero `minss`
  and `maxss` read a denormal as 0, and idle must pass it untouched.
- **`JUCE_DSP_ENABLE_SNAP_TO_ZERO=0`** for Galena: JUCE's polyphase IIR sets its state to 0 at every
  block's end when under 10⁻⁸, so Minimum phase depended on the block size (found by the
  block-size test). The audio thread flushes denormals instead (`ScopedNoDenormals`).
- **Engines** for every factor the rate allows, both filters, are built in `prepare` and kept
  across later prepares (only the plan changes): up to 12 engines, each with its Delta decimator.
- **The curve's Ceiling** is read per oversampled sample on the line between host samples at the up
  path's exact delay, and the smoother is followed by a 1 ms moving average (*Ceiling automation*,
  as built; found by the clicks gate). A host sample whose neighbours share its c takes the held
  path, so a constant Ceiling costs nothing extra; a Ceiling moving every block costs Linear Warm
  1.26 % at 4× and 3.55 % at 16× against 1.08 / 2.96 % still (gated at 1.5 / 4.0 %, PLAN Settled 80).

### Measured (product)

| What | Figure |
|---|---|
| ADAA2 against the exact reference | ≤ 7.3·10⁻¹² uniform, ≤ 3.0·10⁻⁶ near t, e, ±1 (Soft), ≤ 2.9·10⁻⁶ in the ε₂ fallback (Soft, \|d − a\| under 10⁻⁷), ≤ 4.6·10⁻⁶ with every spacing in 10⁻⁷ … 10⁻³ around ε₂ (Smooth, Warm) (`GalenaMeasure selftest` and `[adaa]`, one implementation in `tests/support/AdaaCheck.cpp`; 20 000 to 80 000 points per mode and kind, drawn through `PortableRandom`, so the same points on every platform, #54); the M1 review found 4.7·10⁻⁶ (Smooth near +e, 400 000 triples) and #54 5.3·10⁻⁶ (3.2 million triples, ten other seeds), so ≈ 5·10⁻⁶ worst, inside the 10⁻⁵ bound. ADAA1 ≤ 4.9·10⁻¹⁵ uniform, ≤ 6.3·10⁻⁸ near the boundaries, ≤ 9.7·10⁻⁸ around ε₁. Every value within ±1 |
| Off below the knee (Hard, Soft, Smooth) | the input delayed by T bit for bit, denormals and −0 included, both filters, 44.1–192 kHz, mono and stereo, blocks of 1, 333, 4096 and random 1–4096 |
| Engine magnitude to 20 kHz at 44.1 kHz | Linear ±0.0072, 0.0019, 8·10⁻⁵, 7·10⁻⁵, 7·10⁻⁵ dB (2×–32×); Minimum ±0.0072, 0.0018, 1.5·10⁻⁴, 5·10⁻⁵, 4·10⁻⁵ dB |
| L·C passband (the pre-filter against ADAA's average) | 0.0072, 0.0018, 2.6·10⁻⁵, 4·10⁻⁷, 6·10⁻⁹ dB (2×–32×) |
| Ceiling | zero samples after the safety clip above c, every mode × factor × filter at 48 kHz, sines +6/+12/+24 dB at 61 Hz–15 kHz, noise, a stepped Ceiling sweep 0 → −24 → 0 dB |
| Pre-clip peak on that material | Linear up to +3.80 dB re c, Minimum up to +8.50 dB, Warm Off +1.81 dB; under the bounds of *Overshoot after down-sampling* |
| Delta: Output + Delta − L | −132.9 dB worst, −141.5 best, re L's peak, every mode × factor × filter (M0: −133.6) |
| Delta below the knee | exactly 0, every mode × factor × filter |
| Auto Gain | 1/c exactly −Ceiling dB (±10⁻⁵ dB); under a Ceiling stepping 0 ↔ −24 dB the output peak stays ≤ 1 + 10⁻⁶ at every factor and filter |

**CPU**, % of one core, 48 kHz stereo, 512-sample blocks, 10 s of noise peaking 6 dB over a −6 dBFS
Ceiling, best of three, pinned to one core (`taskset -c 5`), load average 3.9–4.4 on 24 cores
(`GalenaTests "[.perf]"`):

| | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|
| Linear, Hard, Delta off / on | 0.10 / 0.12 | 0.65 / 0.87 | 1.09 / 1.40 | 1.66 / 2.26 | 2.87 / 4.00 | 5.24 / 7.55 |
| **Linear, Warm, Delta off** / on | 0.15 / 0.16 | 0.70 / 0.97 | **1.15** / 1.50 | 1.86 / 2.54 | **3.19** / 4.44 | 5.75 / 8.60 |
| Minimum, Hard, Delta off / on | 0.10 / 0.12 | 0.27 / 0.32 | 0.53 / 0.64 | 0.84 / 1.08 | 1.50 / 2.00 | 2.74 / 3.78 |
| Minimum, Warm, Delta off / on | 0.15 / 0.16 | 0.33 / 0.38 | 0.63 / 0.76 | 1.04 / 1.30 | 1.80 / 2.33 | 3.24 / 4.30 |

The budget (PLAN.md Settled 40): Linear Warm Delta off 4× 1.15 % ≤ 1.5 %, 16× 3.19 % ≤ 4.5 %; tightened
after the M1 review to 1.3 / 3.7 % (Settled 68), and 1.5 / 4.0 % with the Ceiling automated (Settled 80;
*Measured in M1*).

### Seams for the rest of M1

- **GalenaMeasure** (built, *Measured in M1*) reads the safety clip through
  `GalenaChain::setSafetyClipProbe` (before, after, c per host sample and channel) and the latency
  through the processor.
- **The two-pass re-clip study** (Settled 41) is done and dropped: *Two-pass re-clip (M1 study)*.
- Goldens, the corpus and the listening kit: built (*Measured in M1*).

## Two-pass re-clip (M1 study)

PLAN.md Settled 41 asked M1 to measure a two-pass re-clip (clip, ↓OS, ↑OS, clip, ↓OS, then the
safety clip) against the safety clip's residue and aliasing: adopted only if it lowers the aliasing
after the safety clip by at least 15 dB at 4× within the CPU budget, the latency constant per
Filter. **Measured and dropped.** **Measured (study)** on the product's `clip/` and `chain/Engine`
sources compiled unchanged into a study tool (JUCE 9, `-O3 -ffp-contract=off`, snap-to-zero off,
denormals flushed; M1 study, not kept), Ceiling −6 dBFS constant, each pass the product's engine
with pads of 0; its V0 reproduces this file's figures before and after the safety clip within
0.2 dB. Off is unaffected: a re-clip at the host rate is the safety clip itself.

| Variant | Chain |
|---|---|
| V0 | the product: pass 1, DC blocker (Warm), safety clip |
| V1 | pass 1, DC blocker (Warm), pass 2 = Hard at c at the same factor and filter, safety clip |
| V2 | as V1, pass 2 at 2× (C8 + ADAA1) whatever the factor: the cheapest antialiased pass |
| V3 | V1 with a third Hard pass (the trend) |
| V1s | pass 2 in the same mode (Soft): the knee applied twice, a different curve, not a candidate |

Pass 2 is Hard at c because pass 1 is already bounded by c before ↓OS: it touches only the overshoot
the decimator rebuilds. Aliasing after the safety clip, *Aliasing*'s method, worst over 1–15 kHz, gain
over V0, Hard / Soft / Warm, 44.1 and 48 kHz:

| | 4× | 16× |
|---|---|---|
| V1, Linear | +6.3 … +6.4 dB (−27.3 … −27.5 dBc) | +6.0 dB |
| V2, Linear | +6.8 … +6.9 dB (−27.7 … −27.9 dBc) | +6.8 … +6.9 dB |
| V1 / V2, Minimum | +1.1 … +1.4 dB (−18.9 … −19.3 dBc) | +1.1 … +1.5 dB |
| V3, Linear, Hard | +8.8 … +8.9 dB | +9.3 … +9.4 dB |
| V1s, Linear / Minimum, Soft | +13.9 … +14.0 / +2.1 dB | +12.8 / +2.0 dB |

At 2× and 8× V1 gains +6.7 … +6.8 and +6.0 … +6.1 dB (Linear), Minimum +1.0 … +1.5 dB.

- **Each pass halves the overshoot in dB, no more.** A high sine clipped to a near-square leaves
  4/π·c after ↓OS (+2.0 dB); clipping that at c and decimating again leaves +0.9 dB, a third pass
  +0.6 dB, and the hard clip's aliasing follows the excess. Linear gains 6–7 dB at every factor; 15 dB
  would take four or more passes. Minimum's overshoot is its decimator's phase dispersion, which
  every pass rebuilds: +1 to +1.5 dB (the worst fundamental, 7 kHz, −17.7 → −18.9 dBc).
- **It makes in-band aliasing of its own before the safety clip:** −31.6 dBc (Linear), −25.0
  (Minimum) at 8 kHz, 48 kHz, against −80.3 dBc for one pass. Harmonics in pass 1's down-sampler
  transition band (0.455–0.545·fs) pass in part, fold under Nyquist, and pass 2 clips them with the
  fundamental (inferred from where it happens, not isolated). After the safety clip 8 kHz reads
  −31.1 dBc against the product's −35.3, so it is worse there; the before-the-clip gate (Hard 4×
  −67 dBc) would fail if taken after pass 2.
- **Residue** (48 kHz, Hard; dB re c): Linear 4× sines peak −11.8 → −19.1 (V1), white noise RMS −19.0
  → −26.5 (V1) / −29.5 (V2) at +24 dB; Minimum 4× sines −3.5 → −5.7, noise RMS −12.3 → −18.5. The
  pre-clip bound stays the last decimator's (V2: +5.75 dB Linear, +11.74 Minimum). With the DC blocker
  before pass 2, Warm's bass tilt is re-clipped with antialiasing (20 Hz sine at +24 dB: residue −9.4
  → −59.2 dB re c, Linear 4×).
- **Latency:** T doubles: Linear 187 (V1) / 175 (V2) at 44.1 and 48 kHz, 185 / 174 at 88.2 and 96,
  182 / 172 at 176.4 and 192; Minimum 13. Still constant per Filter with pads (Linear's D stays a
  multiple of 1/M), but `GalenaChain::historyLength` (128) and Delta's path would have to grow.
- **Passband:** the second pre-filter and ADAA pass add their error: 4× 0.0037 dB (V1) / 0.0090 dB
  (V2), 2× 0.0145 dB, outside ±0.01. Minimum's group delay at 20 kHz doubles (15.3 → 30.7 samples
  at 48 kHz, 4×).
- **CPU** (the study chain: engines, DC blocker and safety clip; 48 kHz stereo, one core, load
  average 4.3–4.7): V1 adds 0.82 % at 4× and 2.38 % at 16× (Linear, Warm, Delta off), V2 0.47 % at
  both; on the product's 1.15 / 3.19 % that is about 1.97 / 5.57 % (V1) and 1.62 / 3.66 % (V2)
  against the 1.5 / 4.5 % budget (estimated, not run in the product; Delta's path through pass 2 not
  counted).

Against the rule: 6–7 dB (Linear) and 1–1.5 dB (Minimum) instead of 15, over the 4× budget, twice the
latency. Dropped; the safety clip's aliasing stays the price of the sample-peak guarantee (Settled 29),
the look-ahead limiter the user's alternative. Not measured: rates above 48 kHz (latency only),
Smooth, Delta and a Ceiling sweep through two passes, factor-crossfade clicks with Minimum's doubled
dispersion, programme material, listening, and a sparse correction-only second pass (down (clip (up v)
− up v) where v overshoots: cheap on quiet passages, a full pass under dense clipping, so its worst
case is V1's).

## Final stages against the safety clip (#52)

Issue #52 measured four candidates for the stage after the down-sampler against today's safety clip,
whose aliasing on high, heavily clipped content (−20.7 dBc Linear, −17.4 Minimum at 44.1 and 48 kHz;
*What the safety clip does to aliasing*) is issue #48: polyBLAMP on the safety clip, the look-ahead
limiter on programme, a margin under the Ceiling for the oversampled stage, and a final stage driven by
a BS.1770-5 Annex 2 true-peak reading (issue #51). **Measured (study)**: `GalenaMeasure finalstages
--out DIR` (`tools/measure/FinalStages.cpp`), the product chain through the measure tool's rig; the
shipped chain, its goldens and gates unchanged. It writes `finalstages.csv` (every rate, filter, mode,
factor and candidate), `finalstages_sines.csv` (aliasing per fundamental, Hard, 48 kHz, 4×) and
`finalstages_cpu.csv`; not committed, the tool reproduces them bit for bit.

**Method.**

- Every candidate runs offline on v, what the safety clip sees (the probe's "before"), so the product
  code stays as it is; a margin's v is a second render with the Ceiling lowered by m, clipped at the
  original c. Ceiling −6 dBFS, 512-sample blocks.
- Sines: *Aliasing*'s method (4c on an odd bin of N = 16384, 1–15 kHz in 500 Hz steps, P = 1, Warm
  3); the last N samples of v, tiled three times through the candidate, the middle period read. Two
  figures: the gate's non-harmonic energy re the fundamental (**gate**, the yardstick of the gate and
  of Settled 41), and the same without the bins within ±100 Hz of the fundamental and its harmonics
  (**far**). Far drops a limiter's sidebands beside the tone, and with them any aliasing that happens
  to land within 100 Hz of a harmonic: at 48 kHz the bare safety clip reads gate −21.1 / far −58.0
  dBc at 12 kHz and −35.3 / −77.7 at 8 kHz, where its aliases fold onto the harmonics' neighbours.
- Programme: the four corpus excerpts (5 s, run at the configuration's rate whatever they were
  recorded at) and 3 s of pink noise (Kellet's filter), peaks +12 dB over the Ceiling, the first 50 ms
  skipped. Read: the largest sample, the true peak, the level (RMS) against today's output, what the
  stage removes (v − y, RMS and peak re c) and the difference from today's output (RMS re c). **The
  aliasing on programme is not measured, for any candidate.**
- True peak: BS.1770-5 Annex 2, its 48-tap four-phase interpolator from the Recommendation's table, in
  double, at every rate (the Recommendation allows 2× at 96 kHz; 4× is used there too).
- Grid: 44.1, 48 and 96 kHz × both filters × four modes × every factor the rate allows, 136
  configurations, 8.5 min on two threads.

| Candidate | What | Added latency (host samples) |
|---|---|---|
| safety clip | today: the hard clip at c | 0 |
| polyBLAMP 2 / 4 | the safety clip plus the polyBLAMP residual (Esqueda, Bilbao, Välimäki 2016; two-point: linear B-spline, four-point: cubic B-spline kernel) around each crossing of ±c, located on the cubic through four samples and scaled by the slope there; then the hard clip | 2 / 3 |
| limiter H | the look-ahead limiter of *What the safety clip does to aliasing* (the minimum over H samples of min(1, c/\|v\|), two box filters, B1 + B2 − 1 = H, on v delayed by H − 1), then the safety clip | H − 1 |
| limiter H release | the same, its minimum recovering through a 50 ms one-pole; it never rises above the minimum, so the guarantee holds as before | H − 1 |
| true-peak limiter H (release) | the gain each sample needs from its own value and from every BS.1770 point near it: a point between samples k and k + 1 sets k − 1 … k + 2, 4 of the 12 samples it is made from, so the true-peak hold is measured, not guaranteed by construction | H − 1 + 7 |
| margin m | the oversampled stage at c·10^(−m/20), the safety clip at c | 0 |

H is 8, 32, 128 and 480; m is 1, 2, 3, 4.5, 6, 9 and 12 dB.

**The sample-peak guarantee holds for every candidate**: the largest sample is ≤ c in every row, by
the closing hard clip. Behind a limiter that clip never acts (no sample in any row); behind
two-point polyBLAMP it takes 348 (Linear) and 356 (Minimum) samples over the whole grid.

Aliasing after the final stage, worst over the four modes, dBc, gate / far where they differ by more
than 0.05 dB (8× and 32× in the CSV):

| Linear | 44.1: 2× | 4× | 16× | 48: 2× | 4× | 16× | 96: 2× | 4× | 16× |
|---|---|---|---|---|---|---|---|---|---|
| before the stage | −29.3 | −70.5 | −117.1 | −35.5 | −80.3 | −117.4 / −119.9 | −58.1 | −101.7 | −125.2 / −128.2 |
| safety clip | −21.2 | −20.9 | −20.7 | −21.2 | −20.9 | −20.7 | −31.2 | −30.7 | −30.2 |
| polyBLAMP 2 | −12.3 | −12.0 | −11.8 | −13.7 / −13.8 | −13.4 / −13.5 | −13.2 / −13.3 | −24.1 | −23.2 | −22.3 |
| polyBLAMP 4 | −7.9 | −7.5 | −7.1 | −9.5 | −9.0 | −8.7 / −8.8 | −19.9 | −19.0 | −18.1 |
| limiter 32 | −22.9 / −29.3 | −22.0 / −28.8 | −21.7 / −28.2 | −22.5 / −35.5 | −21.7 / −46.4 | −21.3 / −46.2 | −28.9 / −37.5 | −28.2 / −37.9 | −27.7 / −36.7 |
| limiter 32 release | −29.3 | −43.6 / −52.1 | −43.4 / −51.3 | −29.5 / −35.5 | −28.6 / −63.4 | −28.4 / −63.1 | −44.6 / −58.1 | −44.6 / −58.5 | −43.9 / −57.9 |
| limiter 480 release | −29.3 | −52.3 / −70.5 | −52.2 / −117.0 | −32.0 / −35.5 | −30.7 / −76.8 | −30.6 / −77.1 | −47.9 / −58.1 | −48.5 / −69.1 | −47.5 / −68.3 |
| true-peak limiter 32 | −29.3 | −38.6 / −41.0 | −38.6 / −40.8 | −28.6 / −35.5 | −27.9 / −48.6 | −27.6 / −48.3 | −41.7 / −45.4 | −41.6 / −46.3 | −41.1 / −47.1 |
| true-peak limiter 8 release | −29.3 | −57.0 / −64.7 | −57.0 / −64.0 | −32.9 / −35.5 | −32.5 / −70.5 | −32.4 / −69.9 | −55.6 / −58.1 | −56.7 / −71.9 | −55.7 / −71.2 |
| **true-peak limiter 32 release** | −29.3 | **−59.9 / −66.7** | **−60.0 / −65.8** | −32.9 / −35.5 | **−32.6 / −71.7** | **−32.4 / −70.6** | −55.8 / −58.1 | **−56.9 / −72.0** | **−55.9 / −71.3** |
| true-peak limiter 480 release | −29.3 | −60.8 / −70.5 | −60.8 / −111.2 | −33.9 / −35.5 | −33.7 / −80.3 | −33.5 / −84.8 | −57.9 / −58.1 | −61.1 / −75.3 | −60.9 / −75.3 |
| **margin 2 dB** | −28.6 | **−65.2** | −59.3 | −33.3 | **−73.3** | −59.4 | −58.5 | **−97.7** | −123.6 / −127.0 |
| **margin 3 dB** | −27.9 | **−63.7** | **−116.9** | −32.6 | **−70.7** | **−117.1 / −118.4** | −53.4 | **−97.0** | **−123.1 / −126.6** |
| margin 6 dB | −27.2 | −61.4 | −115.8 | −31.3 | −66.8 | −116.9 / −117.1 | −47.0 | −99.1 | −122.1 / −126.0 |

| Minimum | 44.1: 2× | 4× | 16× | 48: 2× | 4× | 16× | 96: 2× | 4× | 16× |
|---|---|---|---|---|---|---|---|---|---|
| before the stage | −29.3 | −70.5 | −117.8 / −118.2 | −35.5 | −80.3 | −117.9 / −118.7 | −58.1 | −101.7 | −125.6 |
| safety clip | −18.0 | −17.7 | −17.4 | −18.0 | −17.7 | −17.4 | −25.6 | −25.4 | −25.1 |
| polyBLAMP 2 | −12.2 | −12.0 | −11.8 | −13.7 / −13.8 | −13.4 / −13.5 | −13.2 / −13.3 | −25.7 | −25.4 | −25.0 |
| limiter 32 release | −29.3 | −43.7 / −47.4 | −43.5 / −47.3 | −25.1 / −35.5 | −24.8 / −57.4 | −24.6 / −57.3 | −36.2 / −54.1 | −36.1 / −55.1 | −35.9 / −55.0 |
| true-peak limiter 8 release | −29.3 | −58.0 | −57.9 | −26.6 / −35.5 | −26.7 / −62.2 | −26.4 / −62.0 | −50.6 / −58.1 | −50.6 / −60.2 | −50.6 / −60.0 |
| **true-peak limiter 32 release** | −29.3 | **−61.1 / −67.7** | **−61.1 / −67.7** | −26.7 / −35.5 | **−26.7 / −69.9** | **−26.4 / −69.8** | −50.7 / −58.1 | **−51.0 / −68.0** | **−51.0 / −68.0** |
| margin 3 dB | −25.5 | −24.9 | −24.2 | −25.6 | −24.9 | −24.2 | −30.4 | −30.1 | −29.4 |
| **margin 4.5 dB** | −27.5 | **−62.3** | **−116.3 / −117.1** | −31.9 | **−68.3** | **−116.3 / −117.2** | −49.4 | **−96.9** | **−122.3** |
| margin 9 dB | −26.9 | −60.4 | −113.4 | −30.7 | −65.2 | −114.6 | −44.5 | −92.9 | −118.9 / −119.2 |

At 2× the curve's own aliasing before the stage (−29.3, −35.5, −58.1 dBc) bounds every candidate. Per
fundamental (Hard, Linear, 48 kHz, 4×; gate / far, `finalstages_sines.csv`):

| | 3 kHz | 5 kHz | 8 kHz | 9 kHz | 11 kHz | 12 kHz | 15 kHz |
|---|---|---|---|---|---|---|---|
| safety clip | −38.7 / −57.6 | −30.7 | −35.3 / −77.7 | −28.7 | −21.1 | −21.1 / −58.0 | −22.2 |
| polyBLAMP 2 | −30.0 / −39.3 | −26.7 | | −36.3 / −36.6 | −18.3 | | −13.4 / −13.5 |
| limiter 32 release | −59.7 / −69.8 | −80.2 / −91.6 | | −61.5 / −75.9 | −77.5 / −80.8 | | −61.6 / −75.2 |
| true-peak limiter 32 | −47.4 / −55.3 | −61.5 / −76.2 | | −57.3 / −65.8 | −66.1 / −78.9 | | −61.2 / −67.0 |
| true-peak limiter 32 release | −62.2 / −71.7 | −80.4 / −91.6 | −32.6 / −77.6 | −73.9 / −82.2 | −79.0 / −80.8 | −44.9 / −71.9 | −75.1 / −80.0 |
| margin 2 dB | −102.4 | −91.5 | −98.4 / −147.7 | −85.8 | −96.3 | −83.4 / −119.2 | −95.5 |

- **polyBLAMP on the safety clip is worse at its worst**, by up to 14 dB, at every rate, filter and
  factor (two-point at 96 kHz, Minimum: equal); better at some fundamentals (9 kHz, two-point: −36.3
  against −28.7 dBc). v is not the smooth signal meeting a flat ceiling once that polyBLAMP models: a
  band-limited, clipped tone crosses ±c on the ripple of its flat tops, and on high tones the clipped
  stretch is shorter than the kernel, so neighbouring corrections overlap (inferred, not isolated).
  Rejected as the safety clip's replacement; for Off see *Rejected and deferred*.
- **The sample-peak limiter's gate figure hardly moves** (−21.3 dBc at H = 32): its gain follows where
  a high tone's peaks fall between samples. Far reads −46 (H = 32) to −68 dBc (H = 480), 48 kHz; a
  50 ms release, holding the gain across the tone's cycles, −63 … −77 dBc far, −28.4 … −30.6 gate. It
  leaves true peaks +1.2 dB over the Ceiling.
- **The true-peak limiter with the release**, by the gate: −59.9 … −61.1 dBc at 44.1 kHz and −50.7 …
  −56.9 at 96 kHz from 4×, but −32.4 … −32.6 (Linear) and −26.4 … −26.7 (Minimum) at 48 kHz, 11.6–11.8
  and 9.0 dB better than the clip there, under Settled 41's 15 dB bar. At 8 kHz, 48 kHz, Linear, it
  reads −32.6 dBc against the bare clip's −35.3: worse there. By far: −65.8 … −72.0 (Linear), −67.7 …
  −69.9 (Minimum) from 4× at every rate. What the 48 kHz gate figure holds sits beside 8 kHz (fs/6)
  and 12 kHz (fs/4), where the true-peak values beat with the sample grid more slowly than the release
  recovers. H = 8 is within 2 dB far on Linear and 7.7–9.7 dB worse on Minimum; without the release,
  −41 … −49 dBc far at H = 32.
- **A margin matches or beats it on sines, by both figures**, at the cost of level. Gate at 4×
  (44.1 / 48 / 96 kHz): Linear 2 dB −65.2 / −73.3 / −97.7 dBc, Linear 3 dB −63.7 / −70.7 / −97.0
  (and the oversampled stage's own −116.9 … −117.1 at 16×, where 2 dB leaves −59), Minimum 4.5 dB
  −62.3 / −68.3 / −96.9. The aliasing left is the oversampled stage's, raised by the louder drive into
  the lowered stage (4×, 48 kHz: −80.3 → −70.7 at 3 dB, −65.2 at 9 dB). Short of the overshoot the
  safety clip still acts (Minimum 3 dB: −24.2). For no clip action on programme as well (every mode
  from 2×) it takes Linear 3 dB (Hard, Soft, Smooth; 2 dB at 96 kHz), Warm 6 dB (4.5 at 96 kHz),
  Minimum 9 dB; the limiters were not held to that test.

On programme (every rate, mode and factor from 2×; true peak dB TP re the Ceiling, sines / programme;
level and RMS dB, re today's output or re c):

| Candidate | Latency | True peak | Level against today | Removed RMS / peak | Difference from today |
|---|---|---|---|---|---|
| before the stage, Linear | — | +2.23 / +4.48 | | | |
| before the stage, Minimum | — | +4.26 / +6.04 | | | |
| safety clip, Linear | 0 | +2.20 / +2.46 | 0 | −34.3 / −4.4 | 0 |
| safety clip, Minimum | 0 | +2.20 / +3.36 | 0 | −31.9 / +0.2 | 0 |
| polyBLAMP 2, Linear | 2 | +2.26 / +2.27 | −0.01 … −0.03 | −33.5 / −4.4 | −40.4 |
| limiter 32 release, Linear | 31 | +1.18 / +1.27 | −0.10 … −0.57 | −24.9 / −4.4 | −25.9 |
| true-peak limiter 8 release, Linear | 14 | 0.00 / +0.01 | −0.14 … −0.60 | −24.5 / −3.9 | −25.5 |
| true-peak limiter 32, Linear | 38 | 0.00 / 0.00 | −0.06 … −0.23 | −29.2 / −4.1 | −31.6 |
| **true-peak limiter 32 release, Linear** | **38** | **0.00 / 0.00** | **−0.14 … −0.62** | −24.3 / −3.8 | −25.2 |
| **true-peak limiter 32 release, Minimum** | **38** | **0.00 / 0.00** | **−0.44 … −1.06** | −18.7 / +0.2 | −19.4 |
| **margin 2 dB, Linear** | **0** | +0.26 / +2.05 | **−1.12 … −1.29** | −46.9 / −9.5 (Warm; none in the other modes) | −20.3 |
| **margin 3 dB, Linear** | **0** | −0.73 / +1.49 | **−1.78 … −2.00** | −56.0 / −12.9 (Warm; none in the other modes) | −17.0 |
| margin 6 dB, Linear | 0 | −3.71 / −0.39 | −3.97 … −4.28 | none | −11.8 |
| **margin 4.5 dB, Minimum** | **0** | −0.06 / +2.63 | **−2.82 … −3.07** | −54.0 / −6.6 | −14.1 |
| margin 9 dB, Minimum | 0 | −4.50 / −0.38 | −6.31 … −6.68 | none | −9.4 |

A limiter removes more than the clip in RMS but as gain, a slow change spread over the programme; the
clip removes less, as corners. The true peak is BS.1770's 4× reading, which can under-read a tone by
up to 0.55 dB at 0.45·fs (the Recommendation's Attachment 1 to Annex 2, **source**): a stage held to
that reading is true-peak safe as BS.1770 meters measure it, not to the continuous waveform.

**Latency and CPU.** Each candidate's added latency is a constant number of samples, the same for
both filters and every rate (table above; the true-peak reading's latest point for a sample comes 7
samples later): with the true-peak limiter at H = 32, T Linear 94 → 132 at 44.1 and 48 kHz (93 →
131 at 96 kHz), Minimum 7 → 45. CPU is **not measured**: the only run stood at load average 9 and
timed study code (PLAN Settled 73). The cost structure: the true-peak reading is 48 multiply-adds per
sample and channel (four phases of 12 taps) at the host rate, whatever the factor; the limiter adds
O(1) per sample (a running minimum, two box filters, the release's one-pole); the margin costs
nothing; polyBLAMP a cubic root-find and two to four table reads per crossing. To be measured on a
quiet machine.

**The choice for #48 is the user's, between two stages, side by side:**

| | Margin (Linear 2–3 dB, Minimum 4.5 dB) | True-peak limiter, H = 32, 50 ms release |
|---|---|---|
| Aliasing on sines, gate / far, from 4× | as good or better: −62.3 … −97.7 dBc at 4×, −116.3 … −123.1 at 16× (3 dB / 4.5 dB), gate and far alike | −59.9 … −61.1 at 44.1, −50.7 … −56.9 at 96, but −26.4 … −32.6 at 48 kHz (gate); −65.8 … −72.0 far |
| Level on programme | −1.1 … −2.0 dB (Linear), −2.8 … −3.1 dB (Minimum) | −0.14 … −0.62 dB (Linear), −0.44 … −1.06 dB (Minimum) |
| Latency | none | 38 samples, both filters |
| Gain riding | none: a fixed lower Ceiling for the curve | yes, 50 ms release |
| True peak (BS.1770) | not held: up to +2.05 / +2.63 dB on programme | held as measured: ≤ +0.005 dB |
| Sample peak | exact (the safety clip behind it, still acting on what the margin leaves) | exact (the safety clip behind it never acted) |
| Aliasing on programme | not measured | not measured |

**Recommended: the true-peak limiter, on level and true peak**, not on aliasing: it costs less level
(at most 0.62 dB against the margins' 1.12–2.00 on Linear, 1.06 against 2.82–3.07 on Minimum), holds
the BS.1770 true peak the margins do not, and its far figure reaches the margins' range; against that,
38 samples, gain riding, and a gate figure at 48 kHz (−32.6 / −26.7 dBc) that misses Settled 41's 15
dB and is worse than the clip at 8 kHz. If #48 is about aliasing alone, a margin wins it. Reading
#48's gate after the stage with the far figure (the ±100 Hz guard) would pass the limiter, but it
would also call the bare clip's 12 kHz −21.1 dBc a −58.0: it hides near-harmonic aliasing as well as
sidebands, so whether that is acceptable is a listening decision for the user, not a finding. Not
measured: listening, aliasing on programme, Delta and Auto Gain behind either stage, Ceiling
automation and the clicks gate through it, release times other than 50 ms, CPU.

**What it means for #51:** if #48 takes the true-peak limiter, it already holds true peaks under the
Ceiling **as measured** (0.00 dB TP on sines, ≤ +0.005 dB on programme, every mode, factor, filter and
rate), not by construction (each BS.1770 point sets the gain of 4 of its 12 samples); #51 then needs
no second stage, only its control (always on, or a sample-peak / true-peak choice where sample peak
runs the same limiter on the sample alone: +1.2 dB TP) and its gate (`ceiling` with a BS.1770
reading), at #48's latency (+38 samples: Linear 132, Minimum 45 at 48 kHz) and cost (48
multiply-adds per sample and channel, to be measured). If #48 takes a margin, #51 needs its own stage:
the margins leave +2.05 dB (Linear 2 dB) to +2.63 dB (Minimum 4.5 dB) on programme. The 4× reading's
under-read (≤ 0.55 dB on the highest tones) is the Recommendation's, a meter's verdict and not a
continuous-waveform bound.

**For listening (#55):** `GalenaMeasure finalstages-listen --out DIR` writes today's safety clip, the
margins (Linear 2 and 3 dB, Minimum 4.5 dB) and the true-peak limiter (H = 32, 50 ms release) as WAV
files at Auto Gain's gain, with the latency removed, on the four excerpts, pink noise, a 1–16 kHz sweep
and tones of 8, 11, 12 and 15 kHz, 12 dB over a Ceiling of −6 dB. Each file is written twice: as
rendered, and in `matched/` at today's RMS. The default grid is 44.1 and 48 kHz, both filters, Hard and
Warm, 16× (about 740 MB). The excerpts are resampled to 48 kHz by a windowed sinc (Kaiser, 64 zero
crossings a side, cut at 0.97 of the lower Nyquist). Today's offline stage matches the processor's
output within −144 dBFS. At 44.1 kHz, where the input is the study's, the levels and programme true
peaks agree with `finalstages.csv` within 0.01 dB.

## Measured in M1: the gates

`GalenaMeasure` (`tools/measure`, the gates in `tests/support`, shared with `GalenaTests
"[gates]"`, `"[golden]"`, `"[measure]"`) through the processor, its controls set through the
parameters and the oversampling state as a host sets them, the safety clip read through the probe.
**Full grids** (`GalenaMeasure all --jobs 2`, 2026-12-11, after the M1 review's and audit's fixes, 77 s,
load average 4.2 at the start and 5.0 at the end, on 24 cores): 44.1, 48 and 96 kHz (latency at all six
rates), both filters, every factor the rate allows, every mode: 3 031 gated rows, **all pass**. **Quick
grids** (`--quick`, the CI form in `GalenaTests "[gates]"`, 5 s, load average 3.8): 521 gated rows, all
pass. Figures **measured (product)**; M0's study
beside them. **After #47** (Linear's own stages; `all --jobs 2`, 2026-12-11, load average 9–12, the grids
grown with Input): 4 095 gated rows, all pass, the four 4× Linear goldens re-recorded (the old ones read
−45.3 dB re the change at worst, overheads in Hard); the rows #47 moved say so below.

| Gate | Measured, full grid (worst) | Limit | M0 study |
|---|---|---|---|
| Self-test | every primitive on its known answer, and ADAA1 / ADAA2 against the exact mean (29 gated rows, 1 reported): ADAA2 ≤ 4.6·10⁻⁶ (Smooth, Warm, spacings about ε₂), ADAA1 ≤ 9.7·10⁻⁸ | 10⁻⁵ | |
| Ceiling | **0 samples over c**, and **0 samples whose c leaves the Ceiling asked for** (static: the parameter's c as the same float; automated: within the steps asked T + 50 ms before), 136 rows each (mode × factor × filter × rate) on sweeps 20 Hz–20 kHz at +6 / +12 / +24 dB, squares 100 Hz / 1 kHz / 3 kHz and impulse trains at +12 / +24 dB, white noise +6 / +12 dB and full scale, noise low-passed at 100 Hz +6 / +24 dB, the four excerpts at +12 dB, the Ceiling automated 0 … −24 dB | 0 | 0 |
| Residue peak, Linear | −2.39 (2×), −1.29, −0.95, −0.88, −0.86 dB re c (32×); Warm −2.58 … −1.09 | its bound −0.56 … +1.63 (#47: −0.56 … +1.62); Warm +5.72 … +6.82 | ≤ bound |
| Residue peak, Minimum | +4.14 (2×), +4.40, +4.61, +4.59, +4.67 dB re c; Warm +3.96 … +4.48 | +9.14 … +9.42; Warm +11.61 … +11.78 | ≤ bound |
| Residue, Off | Hard, Soft, Smooth: nothing over c before the clip; Warm −6.23 dB re c | Warm −0.003 dB | Warm −8.6 |
| Pre-clip peak (reported) | Linear +4.83 … +5.60 dB re c, Minimum +8.23 … +8.67, Warm Off +3.45 | the L1 bounds +5.75 … +6.87, +11.74 … +11.95 | *As built*'s milder material: ≤ +3.80, ≤ +8.50 |
| Residue under an automated Ceiling (reported) | Linear ≤ −2.40, Minimum ≤ +5.34, Warm Off −7.66 dB re c | none (a moving c) | |
| Aliasing before the safety clip | every mode × factor × filter × rate within its limit; table below | *Aliasing*, as built | table below |
| Aliasing after it (reported) | 2× and up: Linear −20.7 … −21.5 dBc, Minimum −17.4 … −18.4 (44.1, 48 kHz); 96 kHz −30.2 … −32.4, −25.1 … −26.9 | | the same ranges |
| Passband / idle | Off (Hard, Soft, Smooth) bit-identical to the input delayed by T; magnitude to 20 kHz ±0.0072 dB worst (2×), 7·10⁻⁷ best; Linear phase against a delay of T ≤ 3.9·10⁻¹² degrees; Minimum group delay at 100 Hz D(M) + pad within 0.01 (6.938 … 7.087 samples) | ±0.01 dB; 0.01° | ±0.0072 dB; 0.0000° |
| Minimum group delay at 20 kHz (reported) | 22.75 … 23.01 (44.1 kHz), 16.00 … 16.20 (48), 7.95 … 8.05 samples (96) | | 15.91 … 16.18 (48 kHz) |
| Auto Gain | −Ceiling dB within 2.0·10⁻⁶ dB at every 0.1 dB step 0 … −24 dB, every factor; under a Ceiling stepping 0 / −24 / −6 / −12 / −3 / −9 dB, the output peak 1.000000 of the 0 dBFS reference | 10⁻⁵ dB; ≤ 1 + 10⁻⁶ | |
| Delta | Output + Delta − L −131.5 dB worst (Warm, 32×, Linear, 48 kHz), −144.5 best, re L's peak; Delta exactly 0 below the knee, every case. #47: −129.3 dB worst (Hard, 8×, Linear, Input +7.5 dB; −132.0 with JUCE's taps on that grid), the float FIR's rounding | −100 dB; 0 | −133.6 |
| Clicks | Ceiling sweeps −89.4 dB (Smooth, 2×, Minimum, 44.1 kHz); Filter change −97.9; Auto Gain −100.4; Delta −101.1; Bypass −109.9; mode −112.6; factor −127.1; Live/Render −137.1 (1 456 rows). #47: Linear's Live/Render −131.0 (none or −142.7 with JUCE's taps), factor −127.6; the rest unchanged | −60 dB | |
| Ceiling glide (70 configurations × 5 rows) | gain ride −72.6 dB worst (Soft, 8×, Minimum, 44.1 kHz); c at 99 % of a step after 20.33 … 20.36 ms; 0 samples turning back; Δ³ ln c 1.07 … 1.13 × the design, every window from the first that holds a sample of the step (a 1 % jump at the step's start, tried by hand, reads 2985×; read only from the fourth sample on, it read 1.07×) | −60 dB; 15–25 ms; 0; ≤ 2 | |
| Factor crossfade near 20 kHz (reported) | Minimum −0.05 dB deepest (15 kHz, 2× → 4×, 44.1 kHz), as the steady engines' phase difference (≤ 12°) predicts; Linear ≤ 0.004 dB (the passband) | | not measured |
| Latency | reported = the table at every rate and filter; 0 of 72 Live × Render × playing/rendering combinations differ; Off's impulse exactly at T; Linear engines T within 10⁻³ at 100 Hz and 10 kHz (measured 0.0); Minimum 6.938 … 7.087 at 100 Hz; a render (Live Off, Render top) the same | ±0.1 (Minimum) | |
| Determinism | the 8 goldens (tests/golden) −273 … −334 dB re what the render changes (identical); bit-identical across blocks of 1, 333, 4096, 17, 512, 2048, 64, 1000 | −60 dB; 0 | |
| Perf (`GalenaMeasure perf --cpu 5`, alone, load average 3.1–5.3) | Linear Warm Delta off 1.07–1.17 % (4×), 2.93–3.21 % (16×) over nine runs (`[.perf]`: 1.14 / 3.32 %); the same with the Ceiling moving every block 1.26–1.33 % / 3.53–3.61 %; the blocks running two engines (Live 4× ↔ 16× every 50 ms, 180 of 281 blocks; 120 of 187 in `--quick`) 3.37–3.71 %; every other case reported (Delta on, 32×, Minimum) | still 1.3 / 3.7 % (Settled 68), automated 1.5 / 4.0 % (Settled 80); ≤ 2 × 16× | 1.36 / 4.42 |

**Aliasing before the safety clip**, worst over 1–15 kHz in 500 Hz steps and both filters, dBc,
after #47 (Linear sets every entry but those marked ᴹ, Minimum's):

| Rate | Mode | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|---|
| 44.1 kHz | Hard | −9.0 | −29.3 | −70.5 | −98.6 | −117.1 | −117.7 |
| | Soft | −9.4 | −30.0 | −73.9 | −113.4 ᴹ | −117.9 | −117.9 |
| | Smooth | −9.7 | −30.9 | −79.2 | −111.0 ᴹ | −118.1 | −118.1 |
| | Warm | −9.5 | −30.4 | −76.0 | −113.3 ᴹ | −118.0 | −118.0 |
| 48 kHz | Hard | −9.0 | −35.5 | −80.3 | −101.6 | **−117.4** | −117.5 |
| | Soft | −9.4 | −36.7 | −84.1 | −114.5 ᴹ | −117.6 | −117.6 |
| | Smooth | −9.7 | −38.2 | −88.8 | −116.1 ᴹ | −117.8 | −117.8 |
| | Warm | −9.5 | −37.5 | −83.5 | −116.7 ᴹ | −117.7 | −117.7 |
| 96 kHz | Hard | −20.8 | −58.1 | −101.7 | −122.8 ᴹ | −125.2 | — |
| | Soft | −22.3 | −65.0 | −115.9 ᴹ | −126.0 | −126.2 | — |
| | Smooth | −24.0 | −77.8 | −117.3 | −127.2 ᴹ | −127.5 | — |
| | Warm | −23.1 | −65.5 | −118.1 | −126.6 | −126.8 | — |

Against the study (*Aliasing*): the same within 0.4 dB where the curve sets the figure; lower where
the stop band set it, Linear's own stages: 16× and 32× by 3.1–5.9 dB (4.2 dB at 96 kHz), 8× but
Hard by 0.3–3.7 dB. With JUCE's taps (M1) the
floor read about 3 dB above the study (Linear: 16× −111.1 / −110.9, 32× −111.1 / −111.0 dBc at
44.1 / 48 kHz, Hard; Minimum 6–8 dB lower), Hard 16× at 48 kHz missing the study's −111 limit by
0.08 dB, which led to Settled 72; *The stop-band floor* found why.

**Clicks, the gate before and after it found the Ceiling's timing** (quick grid, 48 kHz, worst
Ceiling sweep): the chain as first built −51.4 … −54.1 dB, both filters; the
curve's c interpolated at the exact delay alone, Linear −62.1, Minimum −54.5 … −55.8 (the ramp's step
in slope, read differently by the band-limited audio and the host-rate Auto Gain); the 1 ms average
alone (c held), −90.5; both, −96.7 (full grid −89.4). Every other event read −97.9 dB or lower once
the safety clip's removal was put back; read on the raw output, its moved corners reached −39 …
−60 dB in mode switches and Filter changes, a method artefact.

**Goldens** (`tests/golden`, 8 × 132 kB): every mode at 4× Linear and 16× Minimum, each excerpt
twice, a −9 dB Ceiling, Auto Gain on, 0.75 s of the left output from 3.5 s; Basalt's tolerance (the
error at least 60 dB under what the render changes). **Corpus** (`tests/corpus`, 1.5 MB): Basalt's
four AlbumDB excerpts (drums overheads, bass, vocal, a full mix; 5 s, 44.1 kHz, CC BY 4.0), copied.
**Listening kit:** `GalenaMeasure listen --out DIR`, 64 files and a README of levels, not committed.

