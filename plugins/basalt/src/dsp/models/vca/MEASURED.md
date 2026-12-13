# VCA: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured in M2

**Measured (M2)**, `BasaltTests_vca` at 48 kHz (`-s` prints every figure), model level: the
reductions `VcaModel` returns, no chain.

| What | Result | Test |
|---|---|---|
| Static curve, the core's grid (T −60/−30/−10, R 1.5 … ∞, W 0/6/24, Range 40/10, T − 20 … T + 30), Attack 10 ms, Release 1 s | Peak: worst 0.0015 dB on 1 kHz sines, 0.0000 on the carrier; RMS: 0.0073 and 0.0063 dB (carrier on its own reading) | *the static curve with the moving threshold* |
| Coupling, hard knee, carrier, 0.01 dB sweep | knee at T − 3.000, −1.500, −0.600, −0.300, +0.000 dB (Peak) and −2.999, −1.499, −0.599, −0.299, +0.001 (RMS) for 2, 4, 10, 20, ∞; slopes 1 − 1/R to 10⁻⁴ | *the knee moves with the ratio* |
| RMS on pink noise, 20 Hz … 20 kHz (4th-order Butterworth), 9 s, 6.000 dB curve, Release 5.07 × Attack | 5.982 dB at the mark, 5.994 at Attack 100 ms (M0: 6.004, 6.017; another realisation and filter). With Release 1 s: 6.140 and 5.994, the rate limiter holding the level's dips (reported) | *RMS on band-limited pink noise* |
| Exact zeros | bit-identical 0 just under T_eff − W/2, at Ratio 1 for every Threshold −60 … 0, at Range 0, both detectors, Auto on and off | *the reduction is exactly 0* |
| Peak ballistics, Attack 0.02 … 300 ms × Release 5 ms … 5 s × R 2/4/20/∞ | attack within 0.34 % from 0.1 ms, release within 0.21 % of the knob or of 1.01 × Attack; times independent of depth (3, 10, 30 dB) | *attack and release mean the knobs* |
| Peak Auto, the nine rows of *Peak: Auto* | the engine equals the transcription within 10⁻⁶ dB everywhere, and M0's table to its printed digits (0.1122, 7.601, 12.30 s; 0.1919, 7.92, 18.23 s; 0.05837, 5.463, 6.174 s) | *the two-capacitor release* |
| Peak Auto over a held floor | 2 s at 6 dB, a 50 ms burst at 12 dB: back halfway in 61 ms, 6.000 dB at +1 s | *peaks above a held floor* |
| RMS attack from Threshold, Ratio ∞ | 15.790, 6.706, 2.816 ms at the mark for 10, 20, 30 dB (the sheet's 15, 5, 3); Attack 1 and 100 ms on the formula within 0.6 % | *the attack is program-dependent* |
| RMS release | 10 dB per Release within 0.01 % at depths 6, 12, 24 dB, Release 20 ms … 5 s at Attack 1 ms; below the floor the floor itself (80.01 ms at the mark, 50.67 at Attack 10 ms, 506.7 at 100 ms, 1520 at 300 ms) | *the release is a constant rate* |
| Look-ahead 3 and 10 ms | attack side the LA 0 trace shifted, release side identical, both within 10⁻⁶ dB, both detectors (Auto off: Auto's C₂ charges LA longer) | *look-ahead starts the attack early* |
| Stereo | Link 100 % bit-identical over 10 s of noise and Link 0 % = Unlinked to the bit, both detectors; Peak with one channel silent equals the mono key to the bit; RMS one-sided reads 3.01 dB low, centred its own reading, Link 50 % the mean of the two, each within 10⁻⁶ dB | *Link 100 %*, *the louder channel wins*, *linked stereo sums power* |
| Detector switch (warm-up, seed, 30 ms raised cosine, as the lane), 6 dB at R 4 | 1 kHz sine: within 0.0085 dB (Attack 10 ms) and 0.024 dB (300 ms) of the blend, steps no larger than the detectors' own. Carrier, RMS → Peak: 1.30 and 2.05 dB from the blend of settled reductions 2.26 dB apart, no step larger than 0.0025 dB a sample (reported) | *a detector switch* |
| Seed | at Attack 300 ms both stay at the seeded 10 dB within 10⁻⁶ dB; Peak Auto from a seed releases in 108 ms at Release 100 ms (C₂ empty) | *a seed starts the ballistics* |
| Block size | the same bits at blocks 1, 7, 64, 448, 4096, settings still and changing on given samples | *does not depend on the block size* |
| Knob jumps at Attack 0.02 and 10 ms | largest step 0.073 dB a sample; second difference ≤ 1.9·10⁻⁴ dB (Peak, Auto on or off); RMS up to 1.39·10⁻³ dB, its rate limiter meeting its target (10 dB per Release a sample, here 150 ms) | *a knob jump* |
| NaN and ±∞ in the key | the reduction always finite, 0 … Range; 5 s later equal to the clean key's (Peak Auto within 2.2·10⁻⁶ dB) | *a key with NaNs* |
| Distortion, 1 kHz, 6 dB at R 4, hard knee | Peak THD+N −87.3, −100.0, −107.2, −111.1, −114.0 dBc at 10/20, 10/50, 10/100, 10/150, 30/100 ms (M0's THD to 0.1 dB); Auto 10/100 −126.9; reported 1/50 −82.0, 3/100 −97.5, 10/10 −59.8. RMS H3 −67.3, −77.3 dBc at Attack 15.79, 50 ms (formula −67.3, −77.4), THD+N −83.4 and −92.9 at 100 and 300 ms; ∞:1 −64.8 … −90.4 on the formula | *distortion* |
| Real time | nothing allocated once prepared (random settings, layouts, follow and seed); nothing subnormal; exactly 0 again 11 s after a release at Attack 300 ms, Release 5 s (RMS), and after **355 s** with Peak Auto, its 20 s slow stage falling to 10⁻⁶ dB | *nothing allocates*, *nothing goes denormal* |

- **Peak at low frequencies** (reported; R 4, 8.6 dB at T + 10 dB, Attack 10 ms): 50 Hz reads
  −0.160 dB in mean reduction (−0.173 dB on the fundamental) at Release 100 ms and −0.331
  (−0.357) at 50 ms; 100 Hz −0.085 and −0.182. M0's −0.14 and −0.28 used a set-up not recorded
  here, so the two do not compare one to one. RMS at 50 Hz reads +0.187 dB at Release 1 s: above
  the detector's floor the rate limiter holds the ripple's crests.
- **RMS above its floor:** a Release longer than 5.07 × Attack/(1 − 1/R) lets the limiter catch
  the falling half of the 2f ripple, so the reduction sits towards the ripple's crests and its
  harmonic is no longer the single pole's: −77.3 dBc at the mark with Release 1 s, where the
  formula gives −67.3. The gates run at or below the floor, where the model is the 2252's one
  time constant.
- **Corners the specification makes** (not steps): RMS's attack is the detector alone, so the
  hard knee and Range reach the reduction as slope corners, and so does a rising target that
  catches the release limiter (the attack takes over within a sample); its release landed on its
  target with a corner of 10 dB per Release a sample until issue #1 rounded it (core, *Clicks*,
  Landings); Peak Auto's rectifier catches the falling small
  capacitor at the target, a corner of (v1 − v2)/τ1. Through the processor the click gate
  decides whether either shows; at model level the largest is 1.39·10⁻³ dB.
- **Cost** (`[.perf]`, the model with the gain conversion and the matrix, as Clean's; 20 s of pink
  noise, 512-sample blocks, look-ahead 5 ms, the fastest of five passes, load average 3): Peak
  0.132–0.134 % of a core (Attack 10 ms Auto on or off, 0.5 ms, unlinked); RMS 0.163 % linked,
  0.170 % at Attack 0.5 ms, 0.154 % unlinked, 0.205 % at Link 50 % (three logs a sample). Clean
  measured beside it in one binary with the same flags: 0.274 % at Attack 10 ms with Auto, 0.210 %
  at 0.5 ms. Both detectors stay under Clean's cost, so the chain stays under Clean's 0.284 %
  (budget 0.3 %); the chain figure itself waits for the integration.
- **Not done in M2:** S voiced by ear between 3 and 9 dB (no listening here: S stays 6 dB), the
  A/B of the core's feedback loop on the Peak detector, and every row through the processor
  (`BasaltMeasure`), which needs the chain's two VCA engines.
