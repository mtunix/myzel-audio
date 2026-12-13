# Clip: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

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
