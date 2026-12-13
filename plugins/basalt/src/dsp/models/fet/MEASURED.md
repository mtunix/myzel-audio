# FET: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured in M2

**Measured (M2)**, `BasaltTests_fet`, 48 kHz unless stated (2026-11-17). Every gated row passes.

| Gate | Result | Test |
|---|---|---|
| Static curve: 1 kHz sine and carrier, T −60/−30/−10, R 1.5, 2, 4, 8, 12, 20, All, W 0/6/24, Range 40/10, T − 20 … T + 30 dB, Attack 10 ms, Release 1 s | worst **0.0004 dB** on both (T −60, All, W 24); gate ±0.25 | *the static curve at T_eff* |
| M0's static set-up (Attack 0.8 ms, Release 1.1 s, W 6, T −20, −30 … 0 dB) | 1 kHz −0.0000 dB; 100 Hz **−0.0193, −0.0248, −0.0269, −0.0283 dB** at 4, 8, 12, 20:1 (M0: −0.020, −0.025, −0.027, −0.029, gated within 0.0015); 50 Hz −0.042 … −0.056 dB | *100 and 50 Hz reported* |
| Threshold coupling, hard knee, 0.01 dB sweep on the carrier | knee at T **+0.0000, +4.0000, +5.0000, +6.0000 dB** for 4, 8, 12, 20:1; +2.0032 dB at 5.66:1 (log2 5.66 is not exactly 2.5); +0.0001 dB at All; +0.0000 at 2 and 1.5:1; slopes 1 − 1/R to 10⁻⁵; gate ±0.05 | *the threshold moves with the ratio* |
| Ballistics: Attack 0.02 … 300 ms × Release 5 ms … 5 s, R 4, 20, All, Knee 0, 10 dB | attack within **2.1 %** (0.02 ms: 1.021 ×, under one sample), release **1.0000 ×**; at 44.1 kHz attack 1.057 × at 0.02 ms (0.88 sample, inside ±0.25 sample), at 96 kHz 1.009 ×; settled depth 10 dB to 10⁻³; gate ±10 % | *attack and release are the knobs* |
| M0's ballistics table (R 4, attack at Release 300 ms, release at Attack 0.8 ms) | attack 0.0204, 0.0511, 0.2003, 0.8001, 10.000, 100.00 ms for 0.02 … 100 ms (M0: 0.0204, 0.0511, 0.2003, 0.8001, 9.999, 99.95); release 5.000, 50.000, 300.000, 1100.000 ms (M0: 4.979, 49.98, 299.98, 1099.98) | *the M0 simulation's ballistics table* |
| All's lag, carrier step to 10 dB, Attack 0.02, 0.2, 0.8, 10 ms | first reduction at **1.0000 ms** (44.1 kHz: 0.9977 ms, 44 samples); 0.1 dB reached at 1.0003 … 1.1005 ms; 63 % **0.0204, 0.2003, 0.8001, 10.000 ms** after the lag (44.1 kHz 0.0211 … 10.000, 96 kHz 0.0202 … 10.000) | *All's key lag* |
| Look-ahead 3 ms, 1 kHz burst 21 dB over, R 4, 20, All | attack side = the LA 0 trace shifted, release side identical: **0 dB** difference, All included | *look-ahead starts the attack early* |
| Range: 30 dB over T_eff, Range 10, R 20 and All | 10.000 dB; demands past Range 40 (12 and 30 dB over) attack at the knob (±10 %) | *Range sits on the loop's state* |
| Auto Gain and the display's curve against `Reference.h` (T −60 … 0, R 1 … 20 and All, W 0 … 24, Range 0/10/40) | **0** dB difference | *the static reduction the display and Auto Gain read* |
| Identity: Ratio 1; Range 0 (also All); levels under T_eff − W/2 at 8, 12, 20:1 and under T − W/2 at All, both above T − W/2 where ΔT > 0; carrier and 997 Hz sine; look-ahead 0/5/10 ms; blocks 1/64/4096 | every sample exactly 0 (a gain of exactly 1) | *idle is exactly 0* |
| Stereo, 10 s of pink noise, R 4, 20, All | Link 100 %: both channels identical to the bit; Link 0 % = Unlinked to the bit; Link 50 % between them | *Link 100 %* |
| Seed (Settled 33): Attack 300 ms, seeded at 10 dB on the key that gives it | stays within 10⁻⁶ dB of 10 dB, R 4, 20, All | *a seed starts the loop* |
| Warm-up (Settled 56): `follow()` for settleMs + look-ahead, then seeded with the running engine's reduction, linked stereo, Link 70 % | identical to an engine that ran throughout, **to the bit**, R 4, 20, All, Release 5 and 150 ms | *warmed up for settleMs* |
| Block size: blocks 1, 7, 64, 448, 4096, settings still and moving at shared block starts | the same bits | *the output does not depend on the block size* |
| NaN and ±∞ in the key | the same bits as 0 and ±10⁶ there; the reduction finite and within Range | *a key that is not a number* |
| Real-time | nothing allocated in `process`, `follow`, `seed`, `reset`, `staticReduction`, `settleMs` once prepared (random settings, blocks, mono/stereo, look-ahead moving); no subnormal after 150 s of silence at Attack 300 ms, Release 5 s, the state exactly 0 | *allocates nothing*, *nothing goes denormal* |

**Reported, not gated:**

- **100 and 50 Hz** (T −30, Release 1 s, the worst over W 0/6/24 and Range 40/10): at Attack 0.8 ms
  100 Hz −0.005, −0.009, −0.025, −0.038, −0.043, −0.048, −0.057 dB for 1.5, 2, 4, 8, 12, 20:1 and
  All; at the gate's **Attack 10 ms −0.041, −0.078, −0.198, −0.290, −0.326, −0.355, −0.409 dB**.
  50 Hz: −0.012 … −0.111 dB at 0.8 ms, **−0.085 … −0.601 dB** at 10 ms. `PLAN.md`'s Static row
  gates the other feedback models at 100 Hz; with FET's 1 ms hold (Settled 38) 8:1 and above at
  Attack 10 ms would fail it, so FET's 100 Hz is reported and its gate runs at 1 kHz (*Proposed
  changes*, 7, applied; Settled 80). The figures read low: the in-cycle partial release, *1.
  Detector*.
- **Knee region** (Knee 12, R 4, T −30, Release 300 ms; attack measured/set for steps from
  silence ending at T − 4, −2, 0, +2, +4, +6, +10 dB): **3.52, 2.97, 2.36, 1.60, 1.07, 1.00, 1.00 ×**
  at Attack 0.8 ms (3.49 … 1.00 × at 10 ms). The linearised closed loop at the settled level,
  Attack·R·G'(x), predicts 3.50, 3.00, 2.50, 2.00, 1.50, 1.00, 1.00 ×: close inside the knee's
  lower half, pessimistic near its top, where most of the step runs above the knee.
- **In-cycle modulation, THD+N at 6 dB of static reduction** (hard knee, T −30, double-precision
  gain on the sine), Attack 0.02 / 0.8 / 10 ms:

  | | 1 kHz, 48 kHz | 997 Hz, 48 kHz, Release 50 ms / 1.1 s | 1 kHz, 44.1 kHz, Release 50 ms / 1.1 s | 100 Hz, Release 50 ms |
  |---|---|---|---|---|
  | R 4 | below −286 dBc | −82.8 / −106.3, −83.2 / −107.4, −88.3 / −109.0 | −78.1 / −102.2, −78.3 / −102.7, −83.1 / −103.8 | −38.7, −40.4, −45.7 |
  | R 20 | below −285 dBc | −71.3 / −92.0, −71.6 / −92.5, −79.4 / −95.2 | −67.9 / −86.9, −67.8 / −87.3, −74.4 / −90.0 | −36.8, −38.6, −44.3 |
  | All | below −289 dBc | −71.5 / −91.9, −71.6 / −92.6, −79.3 / −95.2 | −67.9 / −86.9, −67.8 / −87.3, −74.4 / −90.0 | −37.2, −39.9, −44.5 |

  At 48 kHz a 1 kHz period is exactly 48 samples, so the 49-sample hold always holds the same
  sampled crest and the gain does not move: the gate table's 1 kHz row reads the arithmetic's
  floor. 997 Hz at 48 kHz and 1 kHz at 44.1 kHz show the crest moving from period to period;
  100 Hz shows the in-cycle modulation the 1 ms hold keeps, −37 to −46 dBc at Release 50 ms.
- **Knob jumps** (carrier 14 dB over T −18, R 4, W 6, a jump every 0.31 s, Attack 0.02 and 10 ms):
  largest step 0.002 … 0.077 dB a sample, second difference inside the 20 ms fades **≤ 2.2·10⁻⁴ dB**
  (Threshold −60 ↔ 0, Ratio 1 ↔ All, 20 ↔ All, 4 ↔ 20, Knee 0 ↔ 24, Range 0 ↔ 40), gated
  < 5·10⁻⁴. After the fades, at Attack 10 ms Threshold −60 ↔ 0 shows **2.9·10⁻³ dB**: the loop
  reaching Range 40 with its demand at 42 dB, where the state's clamp stops a slope of
  (42 − 40)/τ_A at once. A plain step without any knob moving gives the same corner
  (2.6·10⁻³ dB, step 0.087 dB). This is the core's Range on the state (*Range*: clamping the demand
  instead slowed the attack 4–31 ×), shared by every feedback model; reported for the click gate
  through the processor.
- **Ratio 20 ↔ All** (T_eff ramp and lag glide), measured from 0.1 s: 997 Hz sine at Attack
  0.02 ms step 0.010 dB (the T_eff fade's own slope), second difference 1.17·10⁻³ dB, as with the
  key held at 20:1 or All (1.17·10⁻³); pink noise at 0.02 ms 1.54 dB and 1.54 dB (the gain follows
  its key, as held); at Attack 10 ms 3.7·10⁻⁵ dB on the sine (held 1.2·10⁻⁵) and 8.5·10⁻³ on noise
  (held 7.6–8.9·10⁻³). Gated against the held keys (×1.05 plus 5·10⁻⁴).
- **Time knob jumps:** Attack 300 → 0.02 ms mid-attack and Release 5 s → 5 ms mid-release glide
  (largest step 0.022 dB, second difference 1.5·10⁻⁴ dB; gated < 0.05 and < 10⁻³).
- **Cost** (`[.perf]`, the model plus the gain conversion and the matrix, not the chain; stereo,
  48 kHz, 512-sample blocks, 20 s of pink noise into compression, the fastest of five passes,
  load average about 4): **0.163 %** of a core at the defaults, Linked (34 ns a stereo frame);
  0.153 % with look-ahead 5 ms; 0.173 % at 20:1, Attack 0.02 ms, Release 50 ms, Unlinked;
  0.164 % at All, Attack 0.02 ms, look-ahead 10 ms; **0.294 %** with a curve fade running all the
  time (two loops). Budget 0.5 % (`PLAN.md`, *Performance budget*).
