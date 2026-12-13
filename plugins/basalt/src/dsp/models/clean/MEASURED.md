# Clean: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured in M1

**Measured (M1)**, the engine at 48 kHz, `BasaltTests_dynamics` (`tests/dynamics/CleanTests.cpp`):

| What | Result |
|---|---|
| Static curve, the core's grid (T −60/−30/−10, R 1.5 … ∞, W 0/6/24, Range 40/10, T − 20 … T + 30), Attack 10 and 0.1 ms, Release 1 s | 1 kHz sine: worst **0.068 dB**, at the hard knee exactly at Threshold, ∞:1, Attack 10 ms (below); carrier: within 0.0000 dB of `(1 − b)·r(L) + b·r(L + 3.01)` |
| 100 Hz sine, R 4, 10 dB over, hard knee, Attack 2/5/10/30/100 ms | +0.264, +0.341, +0.227, +0.032, −0.000 dB: the M0 table to the third decimal |
| Attack after κ, the M0 steps (6 … 30 dB, R 2 … 20) | 0.992 … 1.011 (2 ms), 0.983 … 1.027 (5 ms), 0.977 … 1.039 (10, 30, 300 ms) of the knob |
| Ballistics grid (Attack 0.02 … 300 ms × Release 5 ms … 5 s × R 2/4/20/∞) | attack within 4.4 %, release within 7.4 % of the knob or the floor (*Release with the RMS half*) |
| Auto release, Attack 1 and 10 ms, Release 50 … 500 ms | sine 0.997 … 1.000 ×, carrier 1.414 … 1.415 × Release |
| Auto release, pink noise (Release 150 and 500 ms) | C² 10.5 at the step: 0.434 and 0.436 × Release against √(2/C²) = 0.437 |
| Auto release, 10 Hz impulses, Release 500 ms | C² 3778: 0.1250 × Release, the clamp |
| Auto release, carrier, Release 5 s | 7.071 s; the tail's rate 0.14165 /s at 5 s and at 20 s (the guard holds C² through silence) |
| Look-ahead 3 and 10 ms, carrier, Attack 0.1 and 10 ms | attack side = the LA 0 trace shifted, release side identical: 0 dB difference |
| Link 100 %, 10 s of two unrelated bursty noises, look-ahead 2 ms, three settings | both channels' reductions identical to the bit; Link 0 % identical to Unlinked to the bit, Auto release included |
| Idle: Ratio 1, Range 0, a sine under the knee | exactly 0 every sample; after a 20 dB burst exactly 0 within 15.3 … 16.5 × Release |
| A seed at 10 dB, Attack 300 ms, the level states run by `follow()` | stays at 10.000000 dB: no swell, no re-attack |
| A switch between two Clean engines mid-attack at Attack 300 ms, Auto on, after the 375 ms warm-up (`[chain][switch]`) | within 8.3·10⁻⁶ dB of an engine that ran throughout |
| Knob jumps at Attack 0.02 ms, the key 14 dB over Threshold, every 0.31 s while the reduction still releases (*a knob jump neither steps nor bends the reduction*) | largest step per sample and second difference: Threshold −60 ↔ 0 dB 0.052 / 1.9·10⁻⁴ dB, Ratio 1 ↔ ∞ 0.023 / 8.4·10⁻⁵, Knee 0 ↔ 24 dB 0.002 / 7.6·10⁻⁶, Range 0 ↔ 40 dB 0.017 / 6.3·10⁻⁵ (the raised cosine's own curvature is about 2·10⁻⁴) |
| CPU, stereo, 48 kHz, look-ahead 5 ms, pink noise, with the gain conversion and the matrix (`[.perf]`) | 0.29 % of a core at the defaults (Attack 10 ms, Auto on), 0.23 % at Attack 0.5 ms with Auto off; after the review's changes (the gain's exp in float among them) 0.274 and 0.209 % |

- **The RMS half over-reads a sine by its ripple:** a one-pole on k² ripples at 2f, and its
  reading tops the sine's peak by up to 10·log10(1 + 1/√(1 + (4πf·τ_RMS)²)): 0.14 dB at 1 kHz and
  1.15 dB at 100 Hz with Attack 10 ms (τ_RMS 2.5 ms). The hold keeps that top, hence the 0.068 dB
  above (b·c of it) where the peak half reads 0. **The identity gate's "input below T − W/2"
  therefore needs that margin on sines with b > 0** (the test uses 0.5 dB at 1 kHz); the carrier
  has none.
- **Through the processor** (`BasaltMeasure all`, Normal and Live, 44.1, 48 and 96 kHz, the core's
  *Through the processor* for the full list): every gated row passes. Static worst 0.068 dB;
  attack within 4.4 % (worst ∞:1, Attack 300 ms), release within 7.5 % of the knob or the floor
  (worst Ratio 2, Attack 300 ms, Release 5 ms: 415.1 ms against the floor's 386.0 ms); Auto
  release: sine 0.997 … 1.000 ×, carrier 1.409 … 1.414 ×, pink noise within 4.3 % of √(2/C²)
  (C² 13.9 at the step), impulse train 0.125 ×, Release 5 s 7.071 s with the tail's rate equal at
  5 and 20 s. Against `PLAN.md`'s older floor 1.01·Attack/κ the 24 rows under the floor read
  1.23 … 1.45 × (reported). The raw samples of every step (`BasaltMeasure ballistics --dump`)
  give the same crossings when measured independently (M1 run: 7 steps, to 10⁻⁴ ms).
- **Settling** (`settleMs`, M1 chain): with b > 0 the RMS half needs 5·τ_RMS (1.25 × Attack) from
  rest, and with Auto release on the crest detectors at least 50 ms; a model or a lane switched
  to waits that long, plus the look-ahead window, before it is heard (`../../dynamics/NOTES.md`,
  *The chain (M1)*); at pure peak with Auto off nothing but the window.
- **Distortion through the processor** (`BasaltMeasure distortion`, M1, after the review: R 4,
  hard knee, a 1 kHz sine at 6 dB of static reduction, THD+N over 50 periods after 25 attack
  constants; THD of harmonics 2–10 within 1 dB of it in every cell):

  | Attack \ Release | 5 ms | 50 ms | 150 ms | 1 s |
  |---|---|---|---|---|
  | 1 ms | −60.8 dBc | −82.0 | −91.7 | −108.2 |
  | 10 ms | −65.1 | −105.0 | −116.6 | −133.0 |
  | 30 ms | −78.7 | −105.5 | −124.1 | −140.7 |

  THD repeats the simulation in *Distortion* above within 0.6 dB, except at Attack 30 ms: −105.5
  against −108.8 dBc at Release 50 ms and −141.5 against −143.0 at 1 s. The simulation predates δ,
  which shortens the internal release constant ((Release − δ) before h, *Release with the RMS
  half*), and a shorter hold ripples more. Gated (Attack ≥ 10 ms,
  Release ≥ 50 ms): 20 rows, worst −95.9 dBc at Attack 100 ms (its Release below Clean's floor
  runs at the floor, 119 ms). At 44.1 kHz the sampled crest of a 1 kHz sine moves from period to
  period, and THD+N reads up to 40 dB above THD at fast settings: gated worst −86.6 dBc (Attack
  10 ms, Release 500 ms), still inside the gate.
