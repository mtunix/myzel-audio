# Vari-mu: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured in M2

**Measured (M2)**, 48 kHz unless stated, `BasaltTests_varimu`:

| What | Result | Test |
|---|---|---|
| d(x) and d'(x) against the transcription (`Reference.h`), Ratio 1 … ∞, Knee 0 … 24, −90 … +130 dB | 6.1·10⁻⁹ dB, slope 1.5·10⁻⁷ | *the model's d(x) is the NOTES' formula* |
| Ratio 4, Knee 6: local ratio at 6, 10, 12, 14, 16, 20, 24 dB of reduction | 4.06, 4.76, 6.32, 9.58, 13.85, 18.89, 19.86 (this file's table to its rounding) | *the NOTES' fits, repeated* |
| The 670's factory curve at Ratio 6, Knee 7.4, T +3.75 dBm (the fit's rounded values) | rms 0.127, max 0.227 dB (M0's unrounded fit: 0.114 / 0.235) | same |
| Static curve, carrier and 1 kHz, the gate table's grid (R 1.5, 2, 4, 6, 10, 20, ∞ × W 0, 6, 12, 24 × Range 40, 10, T − 20 … T + 40) | worst 3.8·10⁻⁶ dB on both | *the carrier and 1 kHz sines* |
| Static curve, 100 Hz (gated), 50 Hz (reported), T −60 and −10 | 4.1·10⁻⁶ dB; 0.130 dB; 3.7·10⁻⁶ dB | *100 Hz gated* |
| Rising ratio, Ratio 4, Knee 6, secants of the settled 1 dB steps at 8, 16, 20 dB of reduction (gate ≤ 5, ≥ 12, ≥ 17) | 4.17, 12.84, 18.56 (the transcription's secants the same; tangents 4.22, 13.85, 18.89) | *the ratio rises with level* |
| Ratio 20 above the knee, secants | 20.000 | same |
| Attack, the reference step, R 1.5, 4, 8, 20 × W 0, 6, 24 × Attack 0.2 … 300 ms (gate ±10 %; 0.1 ms ±15 %; below, 0.1 ms) | worst 4.40 % at 48 kHz, 4.73 % at 44.1 kHz; below 0.1 ms the floor (0.094 … 0.101 ms) | *the reference step reads the knob* |
| Attack between κ's nodes: Ratio 1.05, 1.1, 1.2 … 20 (25 log steps), ∞ × Knee 0 … 24 (15) × Attack 1 and 30 ms | worst 0.84 % | *between the table's nodes* |
| Overshoot, steps to 10, 20, 30 dB, every Attack from 0.02 ms, 44.1 and 48 kHz (gate ≤ 0.05 dB) | 0.0000 dB | *the reference step* |
| Deeper steps (20, 30 dB) from Attack 1 ms | 0.88 … 1.00 × Attack | same |
| Release, Auto off, R 1.5, 4, 20 × Attack 0.1, 10, 300 ms × Release 5 ms … 5 s | worst 0.00 % | *Auto off, the knob 1:1* |
| Range 40 against none, 60 dB over | identical to the bit until the state reaches Range, then 40.00 dB | *Range sits on the loop's state* |
| Auto Gain against r_s(−18 dB) | within 10⁻² dB (exact to the table's 10⁻⁸) | same |
| Link 100 %: both channels' reductions; Link 0 % against Unlinked; 10 s of bursty noise, Auto on and off | bit-identical; bit-identical | *stereo* |
| Seed at Attack 300 ms; warm-up for settleMs plus the look-ahead window, then seeded, Auto off, Link 70 % | stays at the seed within 10⁻⁶ dB; within 1.4·10⁻¹⁴ dB of a model that ran throughout | *switch* |
| Block sizes 1, 7, 64, 448 with settings moving at multiples of 448; 1, 4096 and random with settings still | bit-identical | *the same bits at every block size* |
| Allocation once prepared (random settings, blocks, follow and seed) | none | *nothing allocates* |
| Silence after the 25 s tier charged, no flush-to-zero | no subnormal; exactly 0 after 411 s (Release 5 s), 27.9 s (150 ms), 0.9 s (5 ms) | *nothing goes denormal*, *idle* |
| NaN, +∞, −∞ in the key | every reduction finite and within Range; the clean trace again 1.3 s later | *a NaN or an infinity* |
| Cost: model, gain conversion and matrix, stereo, look-ahead 5 ms, pink noise at 20 dB mean reduction (`[.perf]`, two runs, load 2.4) | 0.329 … 0.336 % (defaults, Auto), 0.333 … 0.346 % (Attack 0.4 ms), 0.310 % (Ratio 1.5, Auto off), 0.317 … 0.330 % (Unlinked), 0.214 … 0.223 % (Ratio 20, closed form); budget 0.5 % | *CPU, stereo at 48 kHz* |

**The attack against M0's calibrated table** (measured/Attack for steps to 10 / 20 / 30 dB at
44.1 kHz; overshoot 0.000 dB in every cell, 48 kHz within 0.01 of these):

| Attack | R 1.5, W 12 | R 4, W 6 | R 8, W 6 | R 20, W 0 |
|---|---|---|---|---|
| 0.02 ms (reads 0.1 ms) | 4.72 / 4.63 / 4.63 | 4.50 / 4.03 / 4.03 | 4.64 / 4.37 / 4.36 | 5.03 |
| 0.05 ms (reads 0.1 ms) | 1.89 / 1.85 / 1.85 | 1.80 / 1.61 / 1.61 | 1.86 / 1.75 / 1.75 | 2.01 |
| 0.1 ms | 0.94 / 0.93 / 0.93 | 0.90 / 0.81 / 0.81 | 0.93 / 0.87 / 0.87 | 1.01 |
| 0.2 ms | 0.97 / 0.96 / 0.96 | 0.95 / 0.85 / 0.85 | 0.97 / 0.91 / 0.90 | 1.00 |
| 10 ms | 1.00 / 0.98 / 0.98 | 1.00 / 0.89 / 0.89 | 1.00 / 0.94 / 0.94 | 1.00 |

M0's simulation of the same, cell for cell within 0.01; the floor removes its 0.24 … 2.83 dB of
overshoot at 0.02 ms.

**κ(Ratio)**, Ratio = 20^(i/19), i = 0 … 19 (`[.calibrate]`, residual 4.4·10⁻⁷ of 30 ms):
1, 1.0000, 0.9956, 0.9755, 0.9560, 0.9319, 0.9089, 0.8931, 0.8869, 0.8892, 0.8974, 0.9090,
0.9222, 0.9357, 0.9489, 0.9613, 0.9726, 0.9828, 0.9920, 1.0000. The Φ it gives at M0's points
(*Attack*, M0's simulation in brackets): R 1.5 0.502 (0.500), R 2 0.292 (0.290), R 4, W 6 0.268
(0.266), R 8, W 6 0.451 (0.448), R 20, W 0 1 (0.994), R 20, W 24 0.454 (0.455).

**Auto release** (Ratio 4, Knee 6, Attack 0.4 ms, 10 dB, then silence; release to 36.8 %), the
engine and `Reference.h`'s transcription of this file's equations on the same carrier (gate:
one 50 ms peak = Release ±10 %, the rest ±10 % of the transcription, growing with the count):

| History | Release 0.3 s | Release 2 s | Transcription | M0's variant (2 s) |
|---|---|---|---|---|
| one 50 ms peak | 0.300 s (1.00 ×) | 2.000 s (1.00 ×) | the same to the ms | 1.99 s |
| 3 peaks of 50 ms, 0.4 s apart | 0.364 s (1.21 ×) | 3.753 s (1.88 ×) | the same | 3.23 s |
| 5 peaks | 0.627 s (2.09 ×) | 6.460 s (3.23 ×) | the same | 6.05 s |
| 8 peaks | 0.737 s (2.46 ×) | 8.045 s (4.02 ×) | the same | 7.75 s |
| 2 s sustained | 1.503 s (5.01 ×) | 9.995 s (5.00 ×) | the same | 9.93 s |
| 30 s sustained | 3.746 s (12.49 ×) | 24.948 s (12.47 ×) | the same | 24.80 s |
| one 200 ms note (reported) | 0.581 s (1.94 ×) | 3.759 s (1.88 ×) | the same | 3.55 s |

After one 50 ms peak at Release 2 s the 5 × memory holds 2.11 dB a second later, the 12.5 × one
0.15 dB: the 25 ms rule keeps the fast state's tail out of them.

**Clicks at model level** (largest step and second difference of the reduction in dB, a key 14 dB
over Threshold −18, knobs jumping between their ends every 0.31 s, Auto off): Threshold −40 ↔ 0,
Ratio 1 ↔ ∞ and 1.5 ↔ 20, Knee 0 ↔ 24, Range 0 ↔ 40 at Attack 0.1 and 10 ms: steps ≤ 0.063 dB,
second differences ≤ 2.6·10⁻⁴ dB (the raised cosine's order, as Clean's). Attack 300 → 0.1 ms
mid-attack: 0.031 dB, 3.0·10⁻⁴; Release 5 s → 5 ms mid-release: 0.023 dB, 9.3·10⁻⁵; Auto off while
the 5 × memory holds the release: 7·10⁻⁴ dB, 1.0·10⁻⁶. Two corners were the model's own, not a
knob's; the click gate showed both through the processor, and since issue #1 both are rounded
(*Through the processor (M2)*):

- **A memory taking over the release:** where the loop's state falls under a charged memory the
  release slope changes within a sample, 1.2·10⁻³ dB (1 s at 14 dB over, Release 150 ms, Auto on,
  10 ms into the release), under the loop's own corner where its release starts after the
  pre-hold, 1.5·10⁻³ dB, on the same stimulus.
- **The state reaching Range** (the core's Range on the state, Settled 29): on the rising curve a
  key 56 dB over Threshold asks for hundreds of dB (the 20:1 top inverted), and the state arrives at
  Range 40 with its slope: 3.1 dB per sample at Attack 0.1 ms (after 0.12 ms), 0.024 at 10 ms,
  7.8·10⁻⁴ at 300 ms. This is why the Threshold row jumps to −40, not −60: at −60 it read a second
  difference of 0.022 dB at Attack 10 ms. Since issue #1 the loop's attack lands on Range on the
  core's 0.5 ms one-pole (`rangeLanding`); FET's loop still stops at its cap, and its click rows
  pass.

**Distortion** (THD+N of a 1 kHz sine at 6 dB of static reduction, Ratio 4, hard knee, Auto off and
on alike): at 48 kHz under −200 dBc, since the 5 ms pre-hold reads the sampled peak exactly and the
gain holds still; at 44.1 kHz, where the sampled crest moves from period to period, −106.5 and
−122.9 dBc at Attack 0.4 ms (Release 0.3, 2 s), −114.4 and −125.4 dBc at 50 ms.
