# Upward: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured in M2

**Measured (M2)**, the engine at 48 kHz, `BasaltTests_upward` (`tests/models/upward/`), against
`Reference.h` (the transcription of *1*–*3*, sample by sample, from rest):

| What | Result |
|---|---|
| `staticReduction` against ℓ(x), T −60 … 0, R 1 … ∞, W 0/6/24, Range 0/10/40, F −90 … −30, x −120 … +10 dB every 0.01 dB | identical (0 dB); exactly 0 at x ≤ F, x ≥ T + W/2, Ratio 1, Range 0 |
| Output slope, 0.005 dB grid, the gate's grid of settings | never below 1/R (no fold-back); the slope continuous at F and F + 12 dB |
| Static gate (T −50/−30/−10, R 1.5 … ∞, W 0/6/24, Range 40/10, F −90/−70/−50, F − 10 … T + 10 dB, Attack 10 ms, Release 1 s) | 1 kHz sine worst **0.029 dB** (T −30, ∞:1, hard knee, F −50, 17 dB under T); carrier worst 6·10⁻⁶ dB; the carrier's output never falls as the input rises; lift exactly 0 at and under Floor |
| Sines, lift 9 dB (T − 12, R 4), reported | Attack 1 / Release 150 ms: 50 Hz −0.199, 100 Hz −0.071, 1 kHz +0.016 dB; 30 / 150 ms: +0.424, +0.245, +0.026; 30 ms / 1 s: −0.005, +0.076, +0.025 (M0's table to 0.01 dB) |
| Pink noise high-passed at 20 Hz, reading T − 12, reported | +0.139 dB (5 / 150 ms), +0.195 (30 / 500 ms), −0.219 (30 ms / 2 s); M0, other noise: +0.12, +0.17, −0.26 |
| Attack (the gate's step), Attack 0.02 … 300 ms × R 1.5/2/4/10/∞ | equal at every ratio; within 7.1 % of the knob from 3 ms (3.213 ms at 3 ms, 10.204 at 10, 100.201 at 100); every row within 0.0001 % of the specified time; 6 dB step at Attack 0.5 ms 6.821 ms (M0 6.8) |
| Lift-in (the gate's step), Release 5 ms … 5 s × R 1.5/2/4/10/∞ × Attack 1/30 ms | within 0.06 % of max(Release, ln 10·τ_RMS/(1 − 1/R)) per 10 dB; the floor 69.1, 46.1, 30.7, 25.6, 23.0 ms at R 1.5, 2, 4, 10, ∞ |
| Auto, Release 150 ms, Attack 5 ms | **208.6** and **606.2 ms** per 10 dB after 0.2 s and 6 s above T (M0 209, 606); after one 20 ms hit 161.4 ms; after 60 s 626.0 ms (h decays during the lift-in, so 5 × is never quite reached); Auto off 150 ms whatever came before |
| Floor sweep 1 dB/s through F … F + 12, R 20 | the lift's second difference ≤ 1.0·10⁻⁶ dB, the core's snap leaving exactly 0 (the curve's own ≈ 7·10⁻¹⁰); a 100 Hz probe through the gains −104.6 dB (Halite's click measure) |
| Floor −90 ↔ −30 dB at 10 dB of lift | probe −67.8 … −66.1 dB at Attack 0.02 ms (the Floor glide's own curvature through the fade, 3.2·10⁻³ dB), −81.8 … −99.5 dB at Attack 10 ms, Release 50 ms … 1 s |
| Knob jumps at Attack 0.02 ms (key under Threshold, every 0.31 s) | Threshold, Ratio, Knee, Range: second difference ≤ 1.39·10⁻³ dB, the Release rate's landing (8.1·10⁻⁵ for Threshold, where nothing lands); probe −100.4, −75.4, −88.8, −69.8 dB; Attack, Release, Auto: nothing moves (−110 dB) |
| Onset from silence over the knee (*Onsets from silence*) | 0.93 dB at T + W/2, 0.69 at + 1 dB, 0.18 at + 6, 0.006 at + 20 (Release 150 ms); 2.47 dB at Release 5 ms, knee 6, + 3 dB; exactly 0 within 86 … 179 ms; the transcription alike |
| Idle | Ratio 1, Range 0, under Floor, silence: exactly 0 from the first sample; over the knee from 200 ms; after a lift, exactly 0 16.5 × Attack after the step over T (2.3 ms at 0.02 ms) |
| Link 100 %, 10 s of two bursty noises, look-ahead 2 ms, three settings | both channels identical to the bit; Link 0 % identical to Unlinked; a source on one channel lifted 15 dB on both (7.5 dB on the quiet one at Link 50 %) |
| Seed | its own lift held at Attack 300 ms (no swell); a 6 dB reduction rises to the 15 dB lift in a straight line at 10 dB per Release; `follow()` for 50 ms then a seed at 0 lifts in at the knob |
| Block sizes 1, 7, 64, 4096 and a mixed cycle, look-ahead, Linked and Unlinked, Auto on | identical to the bit |
| Look-ahead 3 and 10 ms, Attack 0.1 and 10 ms | attack side the LA 0 trace shifted, release side identical: 0 dB |
| Sane key (NaN, ±∞, ±10³⁰⁰ through `saneKey`); every knob's ends | finite, back to the lift within 2 s; a raw NaN past the guard leaves the gain finite (1 once released) |
| Denormals without flush-to-zero, 150 s of silence after Attack 300 ms, Release 5 s | none; lift, mean square and Auto's memory end exactly 0 |
| Allocation, random knobs per block, follow and seed, gains and matrix | none |
| THD+N, 1 kHz at 6 dB of lift, reported (Attack × Release 5 / 50 / 150 ms / 1 s) | 1 ms: −72.1, −72.1, −72.6, −81.8 dBc; 10 ms: −88.6 … −91.1; 30 ms: −98.1; 100 ms: −108.5 |
| CPU, stereo, 48 kHz, the model with `gainFor` and the matrix, 512-sample blocks (`[.perf]`, load average 3–4) | **0.167 %** of a core at the defaults with the key in the lift region, 0.199 % with look-ahead 5 ms, 0.138 % Unlinked with Auto off, 0.084 % with the key over Threshold (budget 0.3 %; Clean read 0.274 % on the same measure in M1, `../clean/NOTES.md`) |
