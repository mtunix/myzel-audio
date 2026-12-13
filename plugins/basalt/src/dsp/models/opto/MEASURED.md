# Opto: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured in M2

**Measured (M2)**, the engine at 48 kHz unless named, `BasaltTests_opto` (`tests/models/opto/`);
the transcription is `tests/models/opto/Reference.h`, written from this file:

| What | Result | Test |
|---|---|---|
| Static curve, the gate's grid (T −60/−30/−10, R 1.5 … ∞, Knee 0/6/24, Range 40/10, T − 20 … T + 30 in 1 dB steps, Attack 50 ms, Release 1 s, Auto off) | 1 kHz sine: worst **0.0195 dB** (T −60, R 2, Knee 0, Range 10, at the cap); carrier: worst **0.0046 dB**. Every row within ±0.25 dB | *the static curve on 1 kHz sines and the carrier* |
| This file's point (1 kHz, R 4, Knee 6, T −30, Attack 10 ms, Release 1 s) | worst +0.040 dB against r_s (M0's simulation read 0.016 dB; not reproduced: the fast part rises at τ_on ≈ 20 ms and falls at τ_ff ≈ 460 ms, so it leans towards the crests of the light's 2 kHz ripple; M0's set-up is not recorded closely enough to say which differs); 100 Hz +0.373 dB, reported | *100 Hz and the NOTES' own point* |
| Attack, carrier, silence → 10 dB, Knee 0/6, R 2/4/20, Attack 2 … 300 ms (and 0.02 … 1 ms against the 2 ms floor) | within **0.89 %** of the knob or the floor (worst R 20, Knee 0, Attack 0.02 ms: 1.982 ms); D_final 10 dB within 10⁻⁴ | *Attack means the 63 % time …* |
| The table against a fresh solve, 60 random points (192 kHz) | worst **0.159 %** of Attack; at the nodes within 10⁻⁵ | *the committed attack table re-solves …* |
| Attack and Release at 44.1 and 96 kHz (R 4/20, Knee 0/6) | within 2.4 % of the knobs | *one table serves every host rate* |
| Release (t50), Auto off, R 2/4/20 × Knee 0/6/24 × Release 30 ms … 5 s | within **8.03 %** (Knee 24, R 2, Release 30 ms: 32.41 ms, the closed form's second-order error this file predicted); from 60 ms within 1.8 %; identical to the transcription | *Release means the time to 50 % …* |
| Depth, Auto off, Release 60 ms, R 4, Knee 6 | t50 60.29 ms after 10 dB, 110.58 ms after 20 dB: **1.834**, the transcription's 1.834 (M0 1.838 without Δ) | *depth slows the release …* |
| History, Auto on, R 4, Knee 6, Release 60 ms | full release **0.550 s** after 0.5 s and **2.313 s** after 10 s (× 4.21); transcription 0.550 / 2.313 s; M0 expected 0.55 / 2.31 s | *the cell's memory lengthens …* |
| History ratio, Release 30 ms … 1 s | R 2.5: 2.37 … 2.41; R 3: 2.92 … 2.98; R 4: 4.13 … 4.30; R 10: 9.08 … 9.55; R 20: 9.12 … 9.75; each within 10⁻³ of the transcription | same |
| **History ratio at R 2 (reported; the gate runs from R 2.5)** | **1.86 … 1.88** at every Release, engine and transcription alike: 10 dB at 2:1 and Knee 6 takes 20 dB of light over Threshold, so 0.5 s already charges the memory to 3.4 dB and the full release after it is 2.0 s at Release 60 ms. Knee 0 stays under 2 up to R 4 (1.40 at R 2, 1.87 at R 4); Knee 24 is over it everywhere (4.3 … 10.2) | *at Ratio 2 the memory's history ratio is reported …* |
| Auto table (R 4, Knee 6, Release 60 ms; M0 without Δ) | t50 63.0 / 93.8 / 150.3 / 1685.8 ms, full 0.550 / 2.313 / 3.596 / 5.359 s for 10 dB 0.5 s / 10 dB 10 s / 20 dB 0.5 s / 20 dB 10 s (M0: 67.0 / 99.4 / 159 / 1690 ms, 0.55 / 2.31 / 3.60 / 5.36 s; the t50s 4 ms shorter by Δ, as M0 said) | *the release table of NOTES' Auto release* |
| Bigger steps attack faster (R 4, Knee 6) | Attack 10 ms: 16.1 / 10.0 / 4.30 / 2.05 ms for 5 / 10 / 20 / 30 dB; Attack 100 ms: 205 / 100 / 26.3 / 9.4 ms | *bigger steps attack faster, reported* |
| Identity: Ratio 1, Range 0, a key 0.25 dB (sine) or 0.01 dB (carrier) under T − 6w, linked, look-ahead 5 ms, Auto on and off | exactly 0 every sample, gain exactly 1 | *idle is exactly 0* |
| Exact 0 after a 15 dB burst | 0.26 s (Release 30 ms, Auto off); 42.7 s (150 ms, Auto on) and 285 s (1 s, Auto on): the memory discharges over 16 × Release before it is under 10⁻⁶ dB | same |
| Range 10, the light 30 dB over | the reduction never above 10 dB; Auto off t50 83.2 ms = Release + the light's 23.0 ms fall to the cap | *Range caps the cell …* |
| Auto Gain | r_s(−18 dB) within 0.01 dB, exactly 0 when T − 6w ≥ −18 dB | *Auto Gain reads r_s at the reference* |
| Link 100 %, 10 s of two bursty noises, look-ahead 2 ms, three settings | reductions, F and S bit-identical every block; Link 0 % = Unlinked to the bit | *Link 100 % gives both channels the same cell …* |
| Look-ahead 3 and 10 ms on the carrier | attack side = the LA 0 trace shifted, release side identical: 0 dB with Auto off; with Auto on the release side differs by 0.010 / 0.032 dB (the cell is lit the look-ahead longer) | *look-ahead starts the attack early …* |
| Seed at 10 dB, Attack 300 ms, after `follow()` for 5·τ_m | Auto off: 10.000000 dB throughout; Auto on: 10.000 … 10.026 dB (the empty memory charges and F follows it down at τ_ff: F + S runs τ_ff·dS/dt over G* meanwhile) | *a seed starts the cell …* |
| A switch mid-attack (Attack 300 ms, 16 dB) against an engine that ran throughout | Auto off within 7·10⁻¹⁴ dB; Auto on within 0.012 dB (the memory starts empty) | same |
| Knob jumps every 0.31 s on a key toggling 30 dB between them, Attack 2 and 10 ms | largest step per sample ≤ 0.023 dB, second difference ≤ 2.2·10⁻⁴ dB (Attack 2 ↔ 300 ms; Threshold 7·10⁻⁵, Ratio 7.5·10⁻⁵, Knee 1.7·10⁻⁵, Range 5.6·10⁻⁵, Release 3·10⁻⁷, Auto release 1.7·10⁻⁶) | *a knob jump neither steps nor bends …* |
| Block sizes 1, 7, 64, 4096 and a mixed cycle, with every knob changed at one sample | bit-identical | *block sizes change nothing* |
| Allocation (process, follow, seed, staticReduction, random settings and block sizes, mono and stereo) | none | *allocates nothing once prepared* |
| Denormals without flush-to-zero, 3 s of noise then 150 s (Auto off) and 700 s (Auto on) of silence at Attack 300 ms, Release 5 s | none; the reduction, F and S end exactly 0 | *nothing goes denormal …* |
| Keys at ±10⁶ and what `saneKey` makes of NaN and ∞, every corner of Threshold, Ratio (1, 1.0001, 4, ∞), Knee, Range (0, 0.01, 40), the time knobs, Auto, Link 50 % | finite, ≥ 0, ≤ Range | *no key or setting the chain can hand it gives a NaN* |
| THD+N, 1 kHz at 6 dB, R 4, hard knee (reported) | Attack 2 ms: −85.5 / −101.7 dBc at Release 60 / 500 ms; 10 ms: −100.9 / −111.1; 50 ms: −116.6 / −121.3 | *THD+N … reported* |
| CPU, stereo, 48 kHz, look-ahead 5 ms, pink noise, with the gain conversion and the matrix (`[.perf]`, load average 4–5) | **0.242 %** of a core at the defaults (Linked 100 %, Auto on); 0.231 % Attack 2 ms Auto off; 0.322 % Link 50 %; 0.305 % Unlinked; 0.309 % Mid/Side; 0.435 % with Threshold moving every block (two cells fading). `PLAN.md`'s budget 0.5 % | *CPU, stereo at 48 kHz* |

- **Low ratios settle slowly upwards.** At 1.5:1 with a hard knee τ_on is 152 × Attack (7.6 s at
  Attack 50 ms), so after a 1 dB step up the last 0.01 dB takes about 30 s; the static test
  therefore steps downwards there, where τ_ff (145 ms at Release 1 s) settles it, the steady
  state being the same. `ref::stepSettleS` gives the time per step; `BasaltMeasure` needs it.
- **What `BasaltMeasure` compares against** (`tests/models/opto/Reference.h`):
  `staticReduction` (r_s), `levelForReduction` (the carrier for a depth; its amplitude 3.01 dB
  below the level), `expectedAttackMs` (Attack floored at 2 ms), `expectedReleaseMs` (Release
  floored at Δ + 1 ms, as t50), `releaseAfterHold`, `fullReleaseS` and `depthRatio` (the history
  and depth rows on the transcription's cell, τ_on from `solveAttackConstantMs` or the engine's
  table), `historyRatioFloor` and `historyGatedFromRatio` (the ratio gated from 2.5) with M0's
  expected values, and `stepSettleS`.
