# Dynamics core: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured in M1

**Measured (M1)**, 48 kHz, `BasaltTests_dynamics`:

| What | Result | Test |
|---|---|---|
| eq. 4 against the paper's form, T −60/−30/−10, R 1.5…20, W 0/6/24 | within 10⁻⁹ dB; slope against the numerical derivative within 10⁻⁵ | *Gain computer: eq. 4* |
| G⁻¹(G(x)) − x, R 1 … 1000, W 0 … 24 | worst 7.1·10⁻¹² dB | *the closed-form inverse* |
| h(ρ) against this file's table | the solve within the table's rounding; the 256-point table within 0.034 % of the solve | *h(rho) matches* |
| Smooth decoupled release (unit cascade, Attack 0.1 … 300 ms, Release 5 ms … 5 s) | worst 0.21 % of the knob (or of the 1.01·τ_A floor) | *the cascade releases in the set time* |
| Running maximum, random lengths 1 … 400 and fades, 200 000 samples | exact | *Running maximum* |
| Feedback loop, static, carrier, R 1.5 … 50 and ∞ (cap 50), W 0/6/24, Range 40/10, T − 20 … T + 30 | worst 0.0001 dB (3 s per 1 dB step where the knee slows the loop) | *the loop settles on eq. 4* |
| Feedback loop, static, 1 kHz and 100 Hz sines, R 4/20/50, W 0/6 | worst 0.0007 dB at both | same |
| Feedback loop, ballistics, Attack 0.02 … 300 ms × Release 5 ms … 5 s × R 2/4/20/50, Knee 0 | attack within 0.34 % from 0.1 ms (0.02 ms within the ±0.25-sample rule), release 0.00 % | *attack and release mean the knobs* |
| Feedback loop without the compensation, R 2/4/8/20 | 0.4990, 0.2484, 0.1232, 0.0480 of the detector's constant: M0's figures to four places | *Floru* |
| Range on the loop's state: ∞, 30 dB over, Range 10; R 20 and 50 with demands past Range 40 | 10.00 dB; attacks at the knob (±10 %) | *Range sits on the state* |
| Look-ahead 3 ms, feedback loop, 1 kHz burst (the set-up under *Look-ahead*) | attack side = the LA 0 trace shifted, release side identical: 0 dB difference | *look-ahead shifts the attack* |
| Allocation once prepared (every block, Clean, key EQ, key delay, glide, window, loop, fade, gains, matrix) | none | *Real-time: allocate nothing* |
| Denormals without flush-to-zero, 150 s of silence after Attack 300 ms, Release 5 s | none; the reduction ends exactly 0 | *nothing goes denormal* |

Clean's own figures are in `../models/clean/NOTES.md`, *Measured in M1*.

**Through the processor** (`BasaltMeasure all` and `perf`, the chain of *The chain (M1)*, Normal
and Live, the M1 gate run after the reviews, 2026-11-17; the same verdicts at 44.1, 48 and 96 kHz,
figures at 48 kHz unless named; every run exits 0):

- **Identity:** 226 gated rows bit-identical: Clean's slot, Normal and Live, every stereo mode,
  look-ahead 0/5/10 ms, key Internal and External, mono and stereo, blocks 1 … 4096 and variable.
  The eight slots without their own engine yet run Clean's: their 1744 rows read 0 as well and
  are reported "not exercised" (review: counted as passes, they made Clean's 226 look like 1970).
- **Static (Clean):** 439 pass, worst 0.068 dB (1 kHz, hard knee at Threshold, ∞:1, Attack
  10 ms); 32 reported (100 and 50 Hz).
- **Ballistics (Clean):** 261 pass: attack within 4.4 % (0.996 … 1.044 ×; 1.057 × at 44.1 kHz for
  Attack 0.02 ms, under 2.5 samples), release within 7.4 % (0.967 … 1.074 ×) of the knob or of
  Clean's floor 1.01·Attack/κ + δ; the look-ahead shift exact at 3 and 10 ms; every Auto release
  row. The attack steps now hold max(5·(Attack + Release), 10·Attack): with 5·(Attack + Release)
  alone a short Release left D_final 0.2–0.5 % low and the attack read up to 0.9 % short (the
  review). 24 rows below the floor are reported against the floor without δ, 1.01·Attack/κ,
  which they read 1.23 … 1.45 × (clean/NOTES.md, *Release with the RMS half*).
- **Clicks (Clean):** 86 gated rows pass (43 per latency), worst −66.0 dB (Look-ahead 0 ↔ 10 ms at
  Attack 0.02 ms; −64.1 dB at 44.1 kHz). After the review each knob runs on a key it can reach:
  the side chain's channels 26 dB apart (Link −72.3 dB at Attack 0.02 ms, −71.9 at 10 ms; Stereo
  −75.0), a key at Threshold for Knee (−77.7 dB), tones inside the key EQ's bands at Attack 10 ms
  (HPF on 1 kHz −73.7, Bell Gain on 1 kHz −67.6, Bell Freq on 16 kHz −72.0, Bell Q on 2 kHz
  −73.3 dB; Key LPF stays on the Nyquist carrier, −72.3), and a key gated 150 ms on and off with
  Release and Auto release moved 10 ms into each release, measured in a window around each move
  (Release −75.0, Auto release −77.7 dB; the same windows with nothing moving −77.8). 98
  reported: Character (M3), the model and detector switches, the no-swell rows, Floor (Upward,
  M2) and Target (Learn's aim only) not exercised; the key EQ rows at Attack 0.02 ms (−23 to
  −48 dB: a 20 µs attack follows its key); the baselines (−78.9 dB on the carriers; at Attack
  0.02 ms −52.3, −58.3 and −68.1 dB on the 1, 2 and 16 kHz tones and −73.6 dB on the internal
  sines, the model following its key).
  - Halite's measure divides the peak third difference by the RMS of the whole render, so a
    render that sits most of its time at another level reads the click against that level: the
    tone rows held with Release 5 s spent most of the render 24 dB down and read −56.7 dB from the
    normalisation alone; at Release 150 ms the same change reads −67.6 dB. The scenarios keep the
    level they are measured at.
- **Stereo:** 20 pass, Link 0 % = Unlinked to the bit with Auto release on and off.
- **Distortion (Clean, new after the review):** THD+N of a 1 kHz sine at 6 dB of static reduction
  (R 4, hard knee, Auto off), the fundamental fitted over 50 whole periods after 25 attack
  constants: 20 gated rows (Attack ≥ 10 ms, Release ≥ 50 ms) pass, worst −95.9 dBc (Attack
  100 ms on Clean's release floor, 119 ms); 22 reported. THD (harmonics 2–10) beside it repeats
  the M0 simulation within 0.6 dB, and reads up to 3.3 dB higher at Attack 30 ms, where δ shortens
  the hold (`../models/clean/NOTES.md`, *Measured in M1*). At 44.1 kHz THD+N reads up to
  40 dB above THD at fast settings (worst gated −86.6 dBc, Attack 10 ms, Release 500 ms): a 1 kHz
  sine has 44.1 samples a period, so its sampled crest moves from period to period, and the held
  peak carries sidebands around the fundamental that harmonics alone do not show.
- **Cost** (`BasaltMeasure perf`, 48 kHz stereo, 512-sample blocks, through the processor, load
  average 3): **0.284 %** of a core at the defaults (Clean, Linked, Normal), 0.279 % Unlinked,
  0.159 % Mid, 0.162 % Side, 0.273 % Mid/Side, 0.282 % Live; **0.365 %** Linked and 0.345 %
  Mid/Side with look-ahead 10 ms, key HPF, LPF and bell on and the side chain on (the review read
  0.32–0.35 % for parts of that and 0.405 % for all of it before the changes under *From the
  reviews*). Reported at other rates: 0.259 / 0.331 % at 44.1 kHz, 0.550 / 0.703 % at 96 kHz.

**Through the processor, M2** (`BasaltMeasure all --model <m>`, 48 kHz, 2026-11-17): every
model on its own engine, the per-model figures in `PLAN.md` (*Milestones*, M2) and in each model's
NOTES (*Through the processor (M2)*). What concerns the core:

- **Switches between engines:** every model to every other and VCA Peak ↔ RMS, at Attack 0.02, 10
  and 300 ms, Normal and Live: no step above −67.6 dB (Halite's method; Upward ↔ the others the
  worst), and no swell: at Attack 300 ms the reduction never leaves the band of the two settled
  reductions ±0.5 dB (0.000 dB outside it, every pair), VCA's detector switch on a 1 kHz sine at
  Attack 10 and 300 ms too. The warm-ups are each model's `settleMs` plus the look-ahead window.
- **Gains above 1** (Upward): Mix, Auto Gain's make-up (a cut, −ℓ(−18)), Listen › Delta and the
  Lift meter take them as they are (`ChainTests`, *Upward's lift passes Mix …*).
- **Range on a feedback loop's state** gives a trajectory that is the unclamped one until Range,
  so a step past Range reads 63 % of Range at 0.25–0.32 × the knob (FET and Vari-mu, R ∞, 30 dB
  over, Range 10). The gate for the loops is therefore that the clamp does not slow an attack
  whose demand passes Range (R 20 to 9 dB under Range 10: 10.0 ms for 10 ms), PLAN.md Settled 76.
- **The look-ahead glide on a Nyquist-rate key** read it through the linear interpolator, which
  nulls it at half a sample: VCA RMS's 0.044 ms mean square at Attack 0.02 ms followed the dips and
  the click gate read −11.7 dB. The tap now glides on whole samples (*Look-ahead*, issue #1).
- **The click gate reads the carrier where a render starts loud** (issue #1, measured): the crest
  is the 3rd difference's peak over the RMS of the whole render after the 0.3 s settle, and a
  330 Hz sine's own 3rd difference reads −78.9 dB against its RMS at 48 kHz (−76.7 at 44.1). A row
  whose render is compressed 15–24 dB everywhere except a stretch at its start reads that stretch's
  carrier near −60 dB with no click in it. Key Bell Gain's first move (+18 dB, every 0.29 s) is
  7 ms old when the window opens (its block starts at 0.293 s), and Opto at Attack 10 ms has
  reduced 0.75 dB: −59.98 dB at 48 kHz and −58.0 at 44.1 are the input's 3rd difference times the
  gain, to 0.2 % (VCA Peak passes at −60.9). Vari-mu's −57.2 dB at 48 kHz is not the carrier
  alone: its crest sits 0.7 ms into the window, where the carrier times the gain reads −60.3 dB,
  and the other 3 dB is the attack moving the gain from 0.4 to 10 dB in 9 ms; against the local
  level it would read about −68 dB.
  The option is the gate's: the crest against the local level, or with the carrier's own 3rd
  difference taken out, rather than the whole render's RMS. Trials outside the
  gate (reverted): the first move at 0.31 s still left a loud start (Opto −59.8 at 44.1 kHz), and
  every knob starting at its second value passed Bell Gain but turned Threshold's start loud
  instead (Opto −51.4 to −57.2, Vari-mu −52.7 to −58.3 dB). The fix is the gate's: since
  2026-12-27 it reads such a row against the same settings held still (Settled 104).

## Preset switches

`BasaltTests "[.pairs]"` (2026-12-26, issue #111): every ordered pair of the 32 factory presets, switched after 1.5 s, on
pink noise at −50, −35 and −20 dBFS RMS and on the committed kick, snare and overheads mixed to −3 dBFS peak. A burst is what a
9 ms window has over the louder of the two presets held still, a dip what it lacks under the quieter. Pairs over 2 dB, and the
worst:

| 832 pairs that change engine | Bursts before | after | Dips before | after |
|---|---|---|---|---|
| noise −50 dB | 50, 21.8 dB | 0, 0.8 dB | 56, 9.3 dB | 1, 2.1 dB |
| noise −35 dB | 31, 9.8 dB | 0, 1.8 dB | 96, 14.7 dB | 0, 0.8 dB |
| noise −20 dB | 51, 10.6 dB | 0, 1.9 dB | 211, 14.7 dB | 2, 2.6 dB |
| drums | 118, 11.3 dB | 12, 3.2 dB | 221, 15.2 dB | 20, 4.9 dB |

What is left, each checked by changing the named setting alone:

- **Drums:** the incoming engine starts at the level heard and moves on at its own Release. Pump → Slow glue starts inside
  Pump's duck and climbs out at 600 ms (−4.9 dB; −0.3 dB with Release 60 ms); Slow glue → Pump starts high while the Pump held
  still is in a duck of its own (+3.2 dB; +1.2 dB with Release 40 ms).
- **Mix:** Parallel crush (40 %) → Everything up −2.6 dB and → Quiet detail −2.2 dB, halfway through the fade: Mix blends as a
  share and the wet gain in dB, so two equal levels sag between them (−0.7 dB with Mix 40 % on both sides).
- **The key EQ,** shared by both engines: Everything up → Backing stack −2.1 dB, the new 120 Hz high-pass taking the
  key under Upward's Floor (0.0 dB without it).

The 160 pairs on one engine change no engine, so nothing here touches them, except where the stereo mode changes too (Centre hold's
bursts at −20 dB went, 6.0 dB before): up to +5.0 dB (Init → Pump) and −5.6 dB (Parallel crush → Picked bass) stay, a jump of
Threshold, Gain, Mix and Auto Gain within one model (#112).

## Jumps of Threshold with Auto Gain

2026-12-27, issue #112. Threshold −12 ↔ −35 dB, Ratio 4, Release 150 ms, Auto Release off; how far the level leaves the range between the two settings held still.

`BasaltTests "[chain][threshold]"` (`BASALT_REPORT=1` prints the rows), a steady key at −12 dB, hard knee, worst of Attack 10, 30 and 100 ms:

| | Clean | VCA | FET | Opto | Vari-mu | Upward |
|---|---|---|---|---|---|---|
| Burst before | 2.7 dB | 3.3 dB | 2.9 dB | 0.0 dB | 2.4 dB | 0.0 dB |
| Dip before | 7.5 dB | 8.8 dB | 6.1 dB | 8.8 dB | 6.0 dB | 0.0 dB (1.2 dB at a key of −40 dB) |
| Both after | 0.0 dB | 0.0 dB | 0.0 dB | 0.0 dB | 0.0 dB | 0.0 dB |

Five committed excerpts at −3 dBFS peak (drums, voice, mix, piano, bass), five models, Attack 10 and 30 ms, Knee 6 dB, 20 ms windows:

| | Burst before | after | Dip before | after |
|---|---|---|---|---|
| drums | 5.8 dB | 0.1 dB | 8.1 dB | 2.0 dB |
| the others | 5.3 dB | 0.7 dB | 11.1 dB | 1.0 dB |

Drums keep the most, probably because the old reduction is still letting go between two hits (inference).

Factory presets on one engine (`"[.pairs]"`, 160 pairs) keep up to 5.0 dB of burst (Init → Pump, drums) and 5.0 dB of dip (Pump → Light touch, noise at −20 dB): each has
a Gain of its own, which moves in 16 ms whatever the reduction does, and Init has Auto Gain off.
